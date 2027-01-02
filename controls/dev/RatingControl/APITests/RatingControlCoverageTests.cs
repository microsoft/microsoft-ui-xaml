// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using System.Collections.Generic;
using System.Linq;
using System.Threading;

using MUXControlsTestApp.Utilities;

using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Automation.Provider;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Data;
using Microsoft.UI.Xaml.Media;
using Microsoft.UI.Xaml.Media.Imaging;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    // RatingControl behaviors that need no real input: the automation peer's RangeValue and Value patterns,
    // re-styling the stamped rating items when FontFamily, ItemInfo or IsEnabled change, re-templating,
    // caption-driven resizing and control-level resource overrides.
    [TestClass]
    public class RatingControlCoverageTests : ApiTestBase
    {
        private const string BackgroundPanelName = "RatingBackgroundStackPanel";
        private const string ForegroundPanelName = "RatingForegroundStackPanel";
        private const int DefaultMaxRating = 5;
        private const double Tolerance = 0.01;

        // Runs a step on the UI thread. An exception thrown by the step (for example a missing template part)
        // is reported as a test failure on the test thread instead of escaping on the UI thread and taking down
        // the test host.
        private static void RunOnUI(Action action)
        {
            Exception error = null;
            RunOnUIThread.Execute(() =>
            {
                try
                {
                    action();
                }
                catch (Exception e)
                {
                    error = e;
                }
            });
            if (error != null)
            {
                Verify.Fail("Unexpected exception on the UI thread: " + error);
            }
        }

        [TestMethod]
        [TestProperty("Description", "The peer's RangeValue pattern reports SmallChange/LargeChange 1, Minimum 0, Maximum = MaxRating and Value 0 when unset, and SetValue writes RatingControl.Value through the control's coercion.")]
        public void CheckRatingRangeValuePatternReportsAndSetsValue()
        {
            RunOnUI(() =>
            {
                var rating = new RatingControl();
                Content = rating;
                Content.UpdateLayout();

                var rangeValue = Require<IRangeValueProvider>(
                    FrameworkElementAutomationPeer.CreatePeerForElement(rating).GetPattern(PatternInterface.RangeValue),
                    "IRangeValueProvider from the RatingControl automation peer");

                Verify.AreEqual(1.0, rangeValue.SmallChange, "SmallChange");
                Verify.AreEqual(1.0, rangeValue.LargeChange, "LargeChange");
                Verify.AreEqual(0.0, rangeValue.Minimum, "Minimum");
                Verify.AreEqual(5.0, rangeValue.Maximum, "Maximum follows the default MaxRating");
                Verify.AreEqual(-1.0, rating.Value, "Precondition: the rating is unset");
                Verify.AreEqual(0.0, rangeValue.Value, "An unset rating (-1) is reported as 0");
                Verify.IsFalse(rangeValue.IsReadOnly, "IsReadOnly follows RatingControl.IsReadOnly (false)");

                rangeValue.SetValue(3);
                Verify.AreEqual(3.0, rating.Value, "SetValue(3) sets RatingControl.Value");
                Verify.AreEqual(3.0, rangeValue.Value, "Value reports the set rating");

                rangeValue.SetValue(2.5);
                Verify.AreEqual(2.5, rating.Value, "SetValue keeps a fractional rating");
                Verify.AreEqual(2.5, rangeValue.Value, "Value reports the fractional rating");

                rangeValue.SetValue(0.5);
                Verify.AreEqual(1.0, rating.Value, "A value between 0 and 1 is coerced to the minimum valid rating 1");
                Verify.AreEqual(1.0, rangeValue.Value, "Value reports the coerced rating");

                rangeValue.SetValue(9);
                Verify.AreEqual(5.0, rating.Value, "A value above MaxRating is clamped to MaxRating");
                Verify.AreEqual(5.0, rangeValue.Value, "Value reports the clamped rating");

                rangeValue.SetValue(-2);
                Verify.AreEqual(-1.0, rating.Value, "A negative value clears the rating to the unset sentinel");
                Verify.AreEqual(0.0, rangeValue.Value, "A cleared rating is reported as 0");
                Verify.AreEqual(DefaultMaxRating, rating.MaxRating, "SetValue never changes MaxRating");

                rating.MaxRating = 7;
                Verify.AreEqual(7.0, rangeValue.Maximum, "Maximum follows a changed MaxRating");
                Verify.AreEqual(1.0, rangeValue.SmallChange, "SmallChange does not depend on MaxRating");
                Verify.AreEqual(1.0, rangeValue.LargeChange, "LargeChange does not depend on MaxRating");
                Verify.AreEqual(0.0, rangeValue.Minimum, "Minimum does not depend on MaxRating");

                rating.IsReadOnly = true;
                Verify.IsTrue(rangeValue.IsReadOnly, "IsReadOnly follows RatingControl.IsReadOnly (true)");
            });
        }

        [TestMethod]
        [TestProperty("Description", "The peer's Value pattern reports an average rating (PlaceholderValue) below 1 too: 0, an average that is too small for two decimals, and fractions.")]
        public void CheckRatingValuePatternReportsAveragesBelowOne()
        {
            RunOnUI(() =>
            {
                var rating = new RatingControl();
                Content = rating;
                Content.UpdateLayout();

                var value = Require<IValueProvider>(
                    FrameworkElementAutomationPeer.CreatePeerForElement(rating).GetPattern(PatternInterface.Value),
                    "IValueProvider from the RatingControl automation peer");

                // The expected numbers are doubles, so that they get the user's decimal separator like the value.
                foreach (var (average, reported) in new[] { (0.0, 0.0), (0.009, 0.0), (0.01, 0.01), (0.123, 0.12), (0.5, 0.5) })
                {
                    Log.Comment("Reading the value for an average of " + average + ".");
                    rating.PlaceholderValue = average;
                    Verify.AreEqual("Community Rating, " + reported + " of 5", value.Value, "Value string for an average of " + average);
                }
            });
        }

        [TestMethod]
        [TestProperty("Description", "The peer's Value pattern parses an integer string into RatingControl.Value (with coercion), ignores text that is not a number, and reports the localized value string.")]
        public void CheckRatingValuePatternParsesStringValues()
        {
            RunOnUI(() =>
            {
                var rating = new RatingControl();
                Content = rating;
                Content.UpdateLayout();

                var value = Require<IValueProvider>(
                    FrameworkElementAutomationPeer.CreatePeerForElement(rating).GetPattern(PatternInterface.Value),
                    "IValueProvider from the RatingControl automation peer");

                Verify.AreEqual("Rating Unset", value.Value, "Value string of an unset rating without placeholder");
                Verify.IsFalse(value.IsReadOnly, "IsReadOnly follows RatingControl.IsReadOnly (false)");

                // Integer strings only: the decimal separator of a fraction depends on the user's language.
                value.SetValue("4");
                Verify.AreEqual(4.0, rating.Value, "SetValue(\"4\") sets RatingControl.Value to 4");
                Verify.AreEqual("Rating, 4 of 5", value.Value, "Value string after SetValue(\"4\")");

                value.SetValue("not a number");
                Verify.AreEqual(4.0, rating.Value, "Text that is not a number leaves the rating unchanged");

                value.SetValue("9");
                Verify.AreEqual(5.0, rating.Value, "A parsed value above MaxRating is clamped to MaxRating");
                Verify.AreEqual("Rating, 5 of 5", value.Value, "Value string after the clamped SetValue");

                value.SetValue("-1");
                Verify.AreEqual(-1.0, rating.Value, "SetValue(\"-1\") clears the rating");
                Verify.AreEqual("Rating Unset", value.Value, "Value string after clearing");

                rating.PlaceholderValue = 3;
                Verify.AreEqual("Community Rating, 3 of 5", value.Value, "An unset rating reports the placeholder value");

                rating.IsReadOnly = true;
                Verify.IsTrue(value.IsReadOnly, "IsReadOnly follows RatingControl.IsReadOnly (true)");
            });
        }

        [TestMethod]
        [TestProperty("Description", "The peer reports the full class name of RatingControl, as the peers of the other controls do.")]
        public void CheckRatingPeerClassName()
        {
            RunOnUI(() =>
            {
                var rating = new RatingControl();
                Content = rating;
                Content.UpdateLayout();

                Verify.AreEqual("Microsoft.UI.Xaml.Controls.RatingControl",
                    FrameworkElementAutomationPeer.CreatePeerForElement(rating).GetClassName(),
                    "UI Automation must get the class name of RatingControl.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Changing FontFamily on a loaded font-glyph RatingControl re-styles every background and foreground glyph with the new font, keeping the glyphs and the item count; image items keep their count and image.")]
        public void CheckRatingFontFamilyChangeRestylesStampedItems()
        {
            RunOnUI(() =>
            {
                var rating = new RatingControl
                {
                    ItemInfo = new RatingItemFontInfo { Glyph = "\uE735", UnsetGlyph = "\uE734" },
                };
                var imageRating = new RatingControl
                {
                    ItemInfo = new RatingItemImageInfo { Image = Bitmap("rating_set.png") },
                };
                var host = new StackPanel();
                host.Children.Add(rating);
                host.Children.Add(imageRating);
                Content = host;
                Content.UpdateLayout();

                var background = TextItems(rating, BackgroundPanelName);
                var foreground = TextItems(rating, ForegroundPanelName);
                Verify.AreEqual(DefaultMaxRating, background.Count, "Background glyph count before the change");
                Verify.AreEqual(DefaultMaxRating, foreground.Count, "Foreground glyph count before the change");
                Verify.IsFalse(background.Concat(foreground).Any(t => t.FontFamily.Source == "Times New Roman"), "Precondition: no item uses the new font yet");

                rating.FontFamily = new FontFamily("Times New Roman");
                VerifyItemsUseFont(rating, "Times New Roman");

                rating.FontFamily = new FontFamily("Segoe UI");
                VerifyItemsUseFont(rating, "Segoe UI");

                Verify.AreEqual(DefaultMaxRating, ImageItems(imageRating, ForegroundPanelName).Count, "Image item count before the font change");
                imageRating.FontFamily = new FontFamily("Times New Roman");
                var imagesAfter = ImageItems(imageRating, ForegroundPanelName);
                Verify.AreEqual(DefaultMaxRating, imagesAfter.Count, "A font change does not add or remove image items");
                for (int i = 0; i < imagesAfter.Count; i++)
                {
                    VerifyImage(imagesAfter[i], "rating_set.png", "Image item " + i + " keeps its image");
                }
            });
        }

        [TestMethod]
        [TestProperty("Description", "Replacing ItemInfo with another info of the same kind on a loaded RatingControl updates every item: unset items show the new UnsetGlyph/UnsetImage (falling back to Glyph/Image) and set items the new Glyph/Image.")]
        public void CheckRatingItemInfoReplacementRestylesStampedItems()
        {
            RunOnUI(() =>
            {
                var rating = new RatingControl
                {
                    ItemInfo = new RatingItemFontInfo { Glyph = "A", UnsetGlyph = "a" },
                };
                var imageRating = new RatingControl
                {
                    ItemInfo = new RatingItemImageInfo { Image = Bitmap("rating_set.png") },
                };
                var host = new StackPanel();
                host.Children.Add(rating);
                host.Children.Add(imageRating);
                Content = host;
                Content.UpdateLayout();

                VerifyTexts(TextItems(rating, BackgroundPanelName), "a", "Background glyphs of info A");
                VerifyTexts(TextItems(rating, ForegroundPanelName), "A", "Foreground glyphs of info A");

                // The rating is unset, so nothing but the ItemInfo change itself updates the foreground glyphs.
                rating.ItemInfo = new RatingItemFontInfo { Glyph = "B", UnsetGlyph = "b" };
                VerifyTexts(TextItems(rating, BackgroundPanelName), "b", "Background glyphs show the UnsetGlyph of info B");
                VerifyTexts(TextItems(rating, ForegroundPanelName), "B", "Foreground glyphs show the Glyph of info B");

                rating.ItemInfo = new RatingItemFontInfo { Glyph = "C" };
                VerifyTexts(TextItems(rating, BackgroundPanelName), "C", "Without an UnsetGlyph the background falls back to Glyph");
                VerifyTexts(TextItems(rating, ForegroundPanelName), "C", "Foreground glyphs show the Glyph of info C");

                Verify.AreEqual(DefaultMaxRating, ImageItems(imageRating, BackgroundPanelName).Count, "Background image count of the first image info");
                Verify.AreEqual(DefaultMaxRating, ImageItems(imageRating, ForegroundPanelName).Count, "Foreground image count of the first image info");

                imageRating.ItemInfo = new RatingItemImageInfo { Image = Bitmap("rating_mouseoverset.png"), UnsetImage = Bitmap("rating_unset.png") };
                var backgroundImages = ImageItems(imageRating, BackgroundPanelName);
                var foregroundImages = ImageItems(imageRating, ForegroundPanelName);
                Verify.AreEqual(DefaultMaxRating, backgroundImages.Count, "Background image count after the new image info");
                Verify.AreEqual(DefaultMaxRating, foregroundImages.Count, "Foreground image count after the new image info");
                foreach (var image in backgroundImages)
                {
                    VerifyImage(image, "rating_unset.png", "Background images show the new UnsetImage");
                }
                foreach (var image in foregroundImages)
                {
                    VerifyImage(image, "rating_mouseoverset.png", "Foreground images show the new Image");
                }
            });
        }

        [TestMethod]
        [TestProperty("Description", "Clearing ItemInfo on a RatingControl that has no template yet is allowed, and a RatingItemImageInfo set afterwards is used for the images when the control loads.")]
        public void CheckRatingItemInfoClearedThenImageInfoBeforeLoad()
        {
            RunOnUI(() =>
            {
                var rating = new RatingControl();
                // A new RatingControl's ItemInfo is still null (the default font info comes from its style, which is
                // applied when it loads), so a local value is set first to make clearing it an actual change.
                rating.ItemInfo = new RatingItemFontInfo { Glyph = "\uE735" };
                rating.ItemInfo = null;
                Verify.IsNull(rating.ItemInfo, "ItemInfo reads back null after clearing it");

                rating.Value = 2;
                Verify.AreEqual(2.0, rating.Value, "Value still works while ItemInfo is null");

                rating.ItemInfo = new RatingItemImageInfo { Image = Bitmap("rating_set.png"), UnsetImage = Bitmap("rating_unset.png") };
                Content = rating;
                Content.UpdateLayout();

                var foreground = ImageItems(rating, ForegroundPanelName);
                var background = ImageItems(rating, BackgroundPanelName);
                Verify.AreEqual(DefaultMaxRating, foreground.Count, "Foreground image count");
                Verify.AreEqual(DefaultMaxRating, background.Count, "Background image count");
                foreach (var image in foreground)
                {
                    VerifyImage(image, "rating_set.png", "Foreground images use Image");
                }
                foreach (var image in background)
                {
                    VerifyImage(image, "rating_unset.png", "Background images use UnsetImage");
                }

                VerifyFilledItems(foreground.Cast<UIElement>().ToList(), 2, "Value 2");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Glyphs that are set after clearing ItemInfo on a RatingControl that has no template yet are shown when the control loads: those of a new RatingItemFontInfo, or after ClearValue the stars of the control's style.")]
        public void CheckRatingItemInfoClearedThenFontInfoBeforeLoad()
        {
            RunOnUI(() =>
            {
                var rating = new RatingControl { ItemInfo = new RatingItemFontInfo { Glyph = "A", UnsetGlyph = "a" } };
                rating.ItemInfo = null;
                rating.ItemInfo = new RatingItemFontInfo { Glyph = "B", UnsetGlyph = "b" };
                var styledRating = new RatingControl { ItemInfo = new RatingItemFontInfo { Glyph = "A", UnsetGlyph = "a" } };
                styledRating.ClearValue(RatingControl.ItemInfoProperty);

                var host = new StackPanel();
                host.Children.Add(rating);
                host.Children.Add(styledRating);
                Content = host;
                Content.UpdateLayout();

                VerifyGlyphs(rating, "B", "b", "New info after null");
                VerifyGlyphs(styledRating, "\uE735", "\uE734", "ClearValue");
            });
        }

        [TestMethod]
        [TestProperty("Description", "A RatingItemFontInfo that replaces a RatingItemImageInfo on a RatingControl that has no template yet is used for the glyphs when the control loads.")]
        public void CheckRatingImageInfoThenFontInfoBeforeLoad()
        {
            RunOnUI(() =>
            {
                var rating = new RatingControl { ItemInfo = new RatingItemImageInfo { Image = Bitmap("rating_set.png") } };
                rating.ItemInfo = new RatingItemFontInfo { Glyph = "A", UnsetGlyph = "a" };
                Content = rating;
                Content.UpdateLayout();

                VerifyGlyphs(rating, "A", "a", "Font info after image info");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Setting ItemInfo of a loaded RatingControl to null takes its items away. An ItemInfo that comes afterwards is shown: glyphs, images, or after ClearValue the stars of the control's style.")]
        public void CheckRatingItemInfoClearedOnLoadedControl()
        {
            RunOnUI(() =>
            {
                var rating = new RatingControl { ItemInfo = new RatingItemFontInfo { Glyph = "A", UnsetGlyph = "a" } };
                Content = rating;
                Content.UpdateLayout();

                rating.ItemInfo = null;
                VerifyNoItems(rating, "Null after a font info");

                rating.ItemInfo = new RatingItemFontInfo { Glyph = "B", UnsetGlyph = "b" };
                VerifyGlyphs(rating, "B", "b", "Font info after null");

                rating.ItemInfo = null;
                double widthWithoutItems = rating.Width;
                const double expectedDefaultWidth = 112.0; // 5 * 16 DIP stars + 4 * 8 DIP spacings
                VerifyClose(expectedDefaultWidth, widthWithoutItems, "Width without items matches default 5-star layout");
                rating.ItemInfo = new RatingItemImageInfo { Image = Bitmap("rating_set.png") };
                Verify.AreEqual(DefaultMaxRating, ImageItems(rating, BackgroundPanelName).Count, "Background image count after null");
                Verify.AreEqual(DefaultMaxRating, ImageItems(rating, ForegroundPanelName).Count, "Foreground image count after null");
                VerifyClose(expectedDefaultWidth, rating.Width, "Width with images matches default 5-star layout");

                rating.ItemInfo = null;
                VerifyNoItems(rating, "Null after an image info");

                rating.ClearValue(RatingControl.ItemInfoProperty);
                VerifyGlyphs(rating, "\uE735", "\uE734", "ClearValue after null");
            });
        }

        [TestMethod]
        [TestProperty("Description", "A RatingControl whose ItemInfo is bound to a value that isn't there yet loads without items. It works without them, also for UI Automation, and shows the glyphs when the value comes.")]
        public void CheckRatingItemInfoBindingWithoutValueOnLoad()
        {
            RunOnUI(() =>
            {
                var rating = new RatingControl();
                rating.SetBinding(RatingControl.ItemInfoProperty, new Binding());
                Content = rating;
                Content.UpdateLayout();
                VerifyNoItems(rating, "No value yet");

                // With items, each of these restyles, replaces or measures them.
                rating.FontFamily = new FontFamily("Times New Roman");
                rating.MaxRating = 1;
                rating.Caption = "Cap";
                Content.UpdateLayout();
                rating.MaxRating = DefaultMaxRating;

                var peer = FrameworkElementAutomationPeer.CreatePeerForElement(rating);
                var rangeValue = Require<IRangeValueProvider>(peer.GetPattern(PatternInterface.RangeValue), "IRangeValueProvider without items");
                var value = Require<IValueProvider>(peer.GetPattern(PatternInterface.Value), "IValueProvider without items");
                rangeValue.SetValue(3);
                Verify.AreEqual(3.0, rangeValue.Value, "RangeValue after SetValue(3) without items");
                string valueWithoutItems = value.Value;
                VerifyNoItems(rating, "Still no value");

                rating.DataContext = new RatingItemFontInfo { Glyph = "A", UnsetGlyph = "a" };
                VerifyGlyphs(rating, "A", "a", "The value came");
                VerifyFilledItems(Panel(rating, ForegroundPanelName).Children.ToList(), 3, "Value 3");
                Verify.AreEqual("Rating, 3 of 5", valueWithoutItems, "Value string without items");
                Verify.AreEqual("Rating, 3 of 5", value.Value, "Value string with items");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Disabling a loaded RatingControl switches its set glyphs to DisabledGlyph (or Glyph when there is none) and re-enabling restores Glyph, without changing the value.")]
        public void CheckRatingIsEnabledToggleSwapsDisabledGlyph()
        {
            RatingControl rating = null;
            RatingControl noDisabledGlyph = null;

            RunOnUI(() =>
            {
                rating = new RatingControl { ItemInfo = new RatingItemFontInfo { Glyph = "G", DisabledGlyph = "D" }, Value = 3 };
                // Distinct Glyph, PlaceholderGlyph and UnsetGlyph and no DisabledGlyph: per RatingControl::GetAppropriateGlyph
                // a disabled item falls back to the Set glyph (Glyph), not to the placeholder or unset glyph.
                noDisabledGlyph = new RatingControl { ItemInfo = new RatingItemFontInfo { Glyph = "H", PlaceholderGlyph = "p", UnsetGlyph = "u" }, Value = 2 };
                var host = new StackPanel();
                host.Children.Add(rating);
                host.Children.Add(noDisabledGlyph);
                Content = host;
                Content.UpdateLayout();

                VerifyTexts(TextItems(rating, ForegroundPanelName), "G", "Enabled: foreground glyphs");
                VerifyTexts(TextItems(noDisabledGlyph, ForegroundPanelName), "H", "Enabled: foreground glyphs (no DisabledGlyph)");
                VerifyTexts(TextItems(noDisabledGlyph, BackgroundPanelName), "u", "Enabled: background glyphs show UnsetGlyph (no DisabledGlyph)");
            });

            SetIsEnabledAndWaitForGlyphs(rating, false, "D");
            SetIsEnabledAndWaitForGlyphs(noDisabledGlyph, false, "H");

            RunOnUI(() =>
            {
                var foreground = TextItems(rating, ForegroundPanelName);
                VerifyTexts(foreground, "D", "Disabled: foreground glyphs show DisabledGlyph");
                Verify.AreEqual(3.0, rating.Value, "Disabling does not change the value");
                VerifyFilledItems(foreground.Cast<UIElement>().ToList(), 3, "Disabled, value 3");
                Verify.IsFalse(noDisabledGlyph.IsEnabled, "Precondition: the second rating is disabled");
                VerifyTexts(TextItems(noDisabledGlyph, ForegroundPanelName), "H", "Disabled without DisabledGlyph: every foreground item falls back to Glyph, not PlaceholderGlyph or UnsetGlyph");
                VerifyTexts(TextItems(noDisabledGlyph, BackgroundPanelName), "u", "Disabled without DisabledGlyph: background items keep UnsetGlyph");
                VerifyFilledItems(TextItems(noDisabledGlyph, ForegroundPanelName).Cast<UIElement>().ToList(), 2, "Disabled without DisabledGlyph, value 2");
            });

            SetIsEnabledAndWaitForGlyphs(rating, true, "G");

            RunOnUI(() =>
            {
                var foreground = TextItems(rating, ForegroundPanelName);
                VerifyTexts(foreground, "G", "Enabled again: foreground glyphs show Glyph");
                Verify.AreEqual(3.0, rating.Value, "Re-enabling does not change the value");
                VerifyFilledItems(foreground.Cast<UIElement>().ToList(), 3, "Enabled again, value 3");
            });
        }

        // Sets IsEnabled and waits for the rating's IsEnabledChanged event (bounded). The control updates its glyphs
        // from its own IsEnabledChanged handler; after the event, the glyphs are read again (bounded, at idle) until
        // they all show 'expectedGlyph'. The caller asserts the final glyphs, so a timeout shows up as a failed check.
        private static void SetIsEnabledAndWaitForGlyphs(RatingControl rating, bool isEnabled, string expectedGlyph)
        {
            var changed = new ManualResetEvent(false);
            DependencyPropertyChangedEventHandler onChanged = (sender, args) =>
            {
                if (args.NewValue is bool value && value == isEnabled)
                {
                    changed.Set();
                }
            };

            RunOnUI(() =>
            {
                rating.IsEnabledChanged += onChanged;
                rating.IsEnabled = isEnabled;
            });
            bool raised = changed.WaitOne(TimeSpan.FromSeconds(5));
            RunOnUI(() => rating.IsEnabledChanged -= onChanged);
            Verify.IsTrue(raised, "IsEnabledChanged was raised for IsEnabled=" + isEnabled);

            var deadline = DateTime.UtcNow + TimeSpan.FromSeconds(5);
            bool updated = false;
            while (!updated && DateTime.UtcNow < deadline)
            {
                IdleSynchronizer.Wait();
                RunOnUI(() => updated = TextItems(rating, ForegroundPanelName).All(t => t.Text == expectedGlyph));
            }
            if (!updated)
            {
                Log.Comment("Foreground glyphs did not all show '" + expectedGlyph + "' within 5 s of IsEnabled=" + isEnabled + ".");
            }
        }

        [TestMethod]
        [TestProperty("Description", "Re-applying the template of a loaded RatingControl builds new template parts with all items and the caption, keeps the value, and later FontFamily changes restyle the new items.")]
        public void CheckRatingRetemplateRebindsNewTemplateParts()
        {
            RunOnUI(() =>
            {
                var rating = new RatingControl { Caption = "Cap", Value = 3 };
                Content = rating;
                Content.UpdateLayout();

                var oldBackground = Panel(rating, BackgroundPanelName);
                var oldForeground = Panel(rating, ForegroundPanelName);
                var oldCaption = Require<TextBlock>(VisualTreeUtils.FindVisualChildByName(rating, "Caption"), "Caption part before re-templating");
                var template = Require<ControlTemplate>(rating.Template, "RatingControl.Template");

                rating.Template = null;
                Content.UpdateLayout();
                Verify.IsNull(VisualTreeUtils.FindVisualChildByName(rating, BackgroundPanelName), "Without a template there is no background panel");

                rating.Template = template;
                Content.UpdateLayout();

                var newBackground = Panel(rating, BackgroundPanelName);
                var newForeground = Panel(rating, ForegroundPanelName);
                var newCaption = Require<TextBlock>(VisualTreeUtils.FindVisualChildByName(rating, "Caption"), "Caption part after re-templating");
                Verify.IsFalse(ReferenceEquals(oldBackground, newBackground), "The background panel is a new instance");
                Verify.IsFalse(ReferenceEquals(oldForeground, newForeground), "The foreground panel is a new instance");
                Verify.IsFalse(ReferenceEquals(oldCaption, newCaption), "The caption is a new instance");
                Verify.AreEqual(DefaultMaxRating, newBackground.Children.Count, "New background panel item count");
                Verify.AreEqual(DefaultMaxRating, newForeground.Children.Count, "New foreground panel item count");
                Verify.AreEqual("Cap", newCaption.Text, "The new caption shows Caption");
                Verify.AreEqual(3.0, rating.Value, "Re-templating keeps the value");
                VerifyFilledItems(newForeground.Children.ToList(), 3, "Value 3 after re-templating");

                rating.FontFamily = new FontFamily("Times New Roman");
                foreach (var item in TextItems(rating, BackgroundPanelName).Concat(TextItems(rating, ForegroundPanelName)))
                {
                    Verify.AreEqual("Times New Roman", item.FontFamily.Source, "A FontFamily change after re-templating restyles the new items");
                }
            });
        }

        [TestMethod]
        [TestProperty("Description", "Changing Caption on a loaded RatingControl replaces an app-set Width with its own size; once the caption is laid out the width is the stars plus caption spacing plus the caption width, and clearing Caption shrinks it back to the stars.")]
        public void CheckRatingCaptionChangeResizesLoadedControl()
        {
            RatingControl rating = null;
            TextBlock caption = null;
            double starsWidth = 0;
            double height = 0;

            RunOnUI(() =>
            {
                rating = new RatingControl();
                Content = rating;
                Content.UpdateLayout();

                caption = Require<TextBlock>(VisualTreeUtils.FindVisualChildByName(rating, "Caption"), "Caption part");
                starsWidth = rating.Width;
                height = rating.Height;
                Verify.IsTrue(starsWidth > 0 && !double.IsNaN(starsWidth), "The control sizes itself to its stars (Width " + starsWidth + ")");
                Verify.AreEqual(32.0, height, "Height is the theme font size for rendering");

                double appWidth = starsWidth + 300;
                rating.Width = appWidth;
                rating.Caption = "Hello";

                // The caption change makes the control size itself again, replacing the app-set Width.
                Verify.IsTrue(Math.Abs(appWidth - rating.Width) > 1, "Setting Caption replaces the app-set Width " + appWidth + " (actual " + rating.Width + ")");
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUI(() =>
            {
                Verify.AreEqual("Hello", caption.Text, "The caption shows Caption");
                Verify.IsTrue(caption.ActualWidth > 0, "The caption has a width once laid out");
                VerifyClose(starsWidth + 12 + caption.ActualWidth, rating.Width, "Width once the caption is laid out");
                Verify.AreEqual(height, rating.Height, "A caption change does not change Height");

                rating.Caption = "";
                VerifyClose(starsWidth, rating.Width, "Clearing Caption shrinks the control back to its stars");
            });
        }

        [TestMethod]
        [TestProperty("Description", "RatingControl font-size-for-rendering and item-spacing resources on the control itself override the theme values for that control only; a rating with only one of the overrides loads and uses the theme value for the other.")]
        public void CheckRatingControlLevelResourcesOverrideTheme()
        {
            RatingControl standard = null;
            RatingControl spaced = null;
            RatingControl small = null;
            string loadError = null;

            RunOnUI(() =>
            {
                standard = new RatingControl();
                spaced = new RatingControl();
                spaced.Resources["RatingControlItemSpacing"] = 16.0;
                // Executed but not observable: RatingControl::EnsureResourcesLoaded reads this resource into a stored
                // caption top margin that nothing reads, so no assertion below checks it.
                spaced.Resources["RatingControlCaptionTopMargin"] = 0.0;
                small = new RatingControl();
                small.Resources["RatingControlFontSizeForRendering"] = 20.0;

                var host = new StackPanel();
                host.Children.Add(standard);
                host.Children.Add(spaced);
                host.Children.Add(small);
                Content = host;

                // Apply each template here, inside this step, so that a failure while the control loads its rendering
                // resources (RatingControl::EnsureResourcesLoaded runs from OnApplyTemplate) is reported as a test
                // failure instead of surfacing later during an idle layout pass. On failure the content is removed so
                // that no later layout pass loads the failed control again.
                var ratings = new[]
                {
                    Tuple.Create("no control-level override", standard),
                    Tuple.Create("only a control-level item-spacing override", spaced),
                    Tuple.Create("only a control-level font-size override", small),
                };
                foreach (var rating in ratings)
                {
                    try
                    {
                        bool applied = rating.Item2.ApplyTemplate();
                        Log.Comment("ApplyTemplate for the rating with " + rating.Item1 + " returned " + applied + ".");
                    }
                    catch (Exception e)
                    {
                        loadError = "Loading a rating with " + rating.Item1 + " must not fail: " + e.Message;
                        Content = null;
                        return;
                    }
                }

                try
                {
                    Content.UpdateLayout();
                }
                catch (Exception e)
                {
                    loadError = "Laying out ratings with control-level resource overrides must not fail: " + e.Message;
                    Content = null;
                }
            });

            Verify.IsNull(loadError, loadError ?? "All ratings loaded");
            if (loadError != null)
            {
                return;
            }

            RunOnUI(() =>
            {
                Verify.AreEqual(DefaultMaxRating, Panel(spaced, ForegroundPanelName).Children.Count, "The rating with only an item-spacing override shows all items");
                Verify.AreEqual(32.0, standard.Height, "The default control uses the theme font size (32)");
                Verify.AreEqual(32.0, spaced.Height, "A spacing override does not change the font size (theme font size 32 is used)");
                Verify.AreEqual(20.0, small.Height, "The control-level font size (20) is used");

                // Same font size, so the per-item spacing differs by exactly 16 - 8 and the width by 4 gaps of that.
                VerifyClose(8.0, Panel(spaced, ForegroundPanelName).Spacing - Panel(standard, ForegroundPanelName).Spacing, "Foreground spacing difference");
                VerifyClose(8.0, Panel(spaced, BackgroundPanelName).Spacing - Panel(standard, BackgroundPanelName).Spacing, "Background spacing difference");
                VerifyClose(4 * 8.0, spaced.Width - standard.Width, "Width difference of the spaced control");
                Verify.IsTrue(small.Width < standard.Width, "Smaller glyphs make a narrower control (" + small.Width + " < " + standard.Width + ")");
            });
        }

        private class ValueChangingVisualStateManager : VisualStateManager
        {
            private readonly Action _onSetState;
            private bool _applied;

            public ValueChangingVisualStateManager(Action onSetState)
            {
                _onSetState = onSetState;
            }

            protected override bool GoToStateCore(Control control, FrameworkElement templateRoot, string stateName, VisualStateGroup group, VisualState state, bool useTransitions)
            {
                if (!_applied && stateName == "Set")
                {
                    _applied = true;
                    _onSetState();
                }
                return base.GoToStateCore(control, templateRoot, stateName, group, state, useTransitions);
            }
        }

        [TestMethod]
        [TestProperty("Description", "Clearing ItemInfo from a glyph TextBlock's FontFamily callback stops the FontFamily update without crashing.")]
        public void CheckRatingFontFamilyCallbackClearingItemInfoDoesNotCrash()
        {
            RunOnUI(() =>
            {
                var rating = new RatingControl { Value = 3 };
                Content = rating;
                Content.UpdateLayout();

                var firstBackgroundGlyph = TextItems(rating, BackgroundPanelName)[0];
                bool callbackFired = false;
                firstBackgroundGlyph.RegisterPropertyChangedCallback(TextBlock.FontFamilyProperty, (sender, dp) =>
                {
                    callbackFired = true;
                    rating.ItemInfo = null;
                });

                rating.FontFamily = new FontFamily("Times New Roman");

                Verify.IsTrue(callbackFired, "FontFamily property-changed callback must have fired");
                Verify.IsNull(rating.ItemInfo, "ItemInfo was cleared by the callback");
                VerifyNoItems(rating, "Clearing ItemInfo during FontFamily update removes stamped items without crashing");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Changing Value from a custom VisualStateManager during an ItemInfo kind change is reflected in the final foreground item clips.")]
        public void CheckRatingItemInfoKindChangePreservesVisualStateManagerValueChange()
        {
            RunOnUI(() =>
            {
                var rating = new RatingControl { Value = 2 };
                Content = rating;
                Content.UpdateLayout();

                var templateRoot = Require<FrameworkElement>(VisualTreeHelper.GetChild(rating, 0), "RatingControl template root");
                VisualStateManager.SetCustomVisualStateManager(templateRoot, new ValueChangingVisualStateManager(() => rating.Value = 4));

                rating.ItemInfo = new RatingItemImageInfo
                {
                    Image = Bitmap("rating_set.png"),
                    UnsetImage = Bitmap("rating_unset.png"),
                };
                Content.UpdateLayout();

                Verify.AreEqual(4.0, rating.Value, "Custom VisualStateManager updated Value to 4");
                VerifyFilledItems(Panel(rating, ForegroundPanelName).Children.ToList(), 4, "Final foreground clips reflect Value=4 set during stamping");

                // Also isolate UpdateRatingItemsAppearance re-entrancy via Value (without OnItemInfoChanged's trailing refresh).
                VisualStateManager.SetCustomVisualStateManager(templateRoot, new ValueChangingVisualStateManager(() => rating.Value = 5));
                rating.Value = 1;
                Content.UpdateLayout();

                Verify.AreEqual(5.0, rating.Value, "Custom VisualStateManager updated Value to 5 during Value change");
                VerifyFilledItems(Panel(rating, ForegroundPanelName).Children.ToList(), 5, "Outer superseded UpdateRatingItemsAppearance must not overwrite Value=5 clips with Value=1");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Changing Value from a foreground glyph TextBlock callback during CustomizeStackPanel aborts the superseded loop so remaining stars keep the newer state's glyph.")]
        public void CheckRatingCustomizeStackPanelAbortsOnReentrantValueChange()
        {
            RunOnUI(() =>
            {
                var rating = new RatingControl
                {
                    PlaceholderValue = 3,
                    Value = -1,
                    ItemInfo = new RatingItemFontInfo
                    {
                        Glyph = "A",
                        PlaceholderGlyph = "p",
                        UnsetGlyph = "u",
                    },
                };
                Content = rating;
                Content.UpdateLayout();

                var foregroundGlyphs = TextItems(rating, ForegroundPanelName);
                Verify.AreEqual(5, foregroundGlyphs.Count);
                bool textCallbackFired = false;
                foregroundGlyphs[0].RegisterPropertyChangedCallback(TextBlock.TextProperty, (sender, dp) =>
                {
                    if (!textCallbackFired)
                    {
                        textCallbackFired = true;
                        rating.Value = -1;
                    }
                });

                // Setting Value=2 transitions foreground glyphs from Placeholder ("p") to Set ("A");
                // the callback on item 0 reverts Value=-1 (Placeholder), so the superseded outer loop
                // must stop and leave all foreground items showing "p" with 3 filled clips.
                rating.Value = 2;
                Content.UpdateLayout();

                Verify.IsTrue(textCallbackFired, "Foreground TextBlock.Text callback must have fired");
                Verify.AreEqual(-1.0, rating.Value, "Callback reverted Value to -1");
                foreach (var glyph in TextItems(rating, ForegroundPanelName))
                {
                    Verify.AreEqual("p", glyph.Text, "Superseded CustomizeStackPanel loop must not overwrite foreground glyphs with 'A'");
                }
                VerifyFilledItems(Panel(rating, ForegroundPanelName).Children.ToList(), 3, "PlaceholderValue=3 clips remain intact");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Setting RatingControlFontSizeForRendering to 80 with RatingItemImageInfo and no Caption refreshes stack-panel translations after sizing.")]
        public void CheckRatingImageInfoWithLargeFontSizeRefreshesTranslationsAfterSizing()
        {
            RatingControl rating = null;
            RunOnUI(() =>
            {
                rating = new RatingControl
                {
                    Value = 3,
                    ItemInfo = new RatingItemImageInfo
                    {
                        Image = Bitmap("rating_set.png"),
                        UnsetImage = Bitmap("rating_unset.png"),
                    },
                    Template = (ControlTemplate)Microsoft.UI.Xaml.Markup.XamlReader.Load(
                        "<ControlTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' " +
                        "xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' TargetType='RatingControl'>" +
                        "<Grid>" +
                        "<StackPanel x:Name='RatingBackgroundStackPanel' Orientation='Horizontal'>" +
                        "<StackPanel.RenderTransform><TransformGroup><ScaleTransform ScaleX='0.5' ScaleY='0.5'/>" +
                        "<TranslateTransform x:Name='RatingBackgroundStackPanelTranslateTransform'/></TransformGroup></StackPanel.RenderTransform>" +
                        "</StackPanel>" +
                        "<StackPanel x:Name='RatingForegroundStackPanel' Orientation='Horizontal'>" +
                        "<StackPanel.RenderTransform><TransformGroup><ScaleTransform ScaleX='0.5' ScaleY='0.5'/>" +
                        "<TranslateTransform x:Name='RatingForegroundStackPanelTranslateTransform'/></TransformGroup></StackPanel.RenderTransform>" +
                        "</StackPanel>" +
                        "</Grid></ControlTemplate>"),
                };
                rating.Resources["RatingControlFontSizeForRendering"] = 80.0;
                Content = rating;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUI(() =>
            {
                VerifyClose(80.0, rating.ActualHeight, "Control ActualHeight matches RatingControlFontSizeForRendering");
                var bgPanel = Panel(rating, BackgroundPanelName);
                var fgPanel = Panel(rating, ForegroundPanelName);
                var bgTransform = ((TransformGroup)bgPanel.RenderTransform).Children.OfType<TranslateTransform>().First();
                var fgTransform = ((TransformGroup)fgPanel.RenderTransform).Children.OfType<TranslateTransform>().First();
                VerifyClose(20.0, bgTransform.Y, "Background TranslateTransform.Y is refreshed after sizing");
                VerifyClose(20.0, fgTransform.Y, "Foreground TranslateTransform.Y is refreshed after sizing");
            });
        }

        private static T Require<T>(object value, string what) where T : class
        {
            var typed = value as T;
            if (typed == null)
            {
                throw new InvalidOperationException(what + " was not found (got " + (value == null ? "null" : value.GetType().FullName) + ").");
            }
            return typed;
        }

        private static StackPanel Panel(RatingControl rating, string name)
        {
            return Require<StackPanel>(VisualTreeUtils.FindVisualChildByName(rating, name), name);
        }

        private static List<TextBlock> TextItems(RatingControl rating, string panelName)
        {
            return Panel(rating, panelName).Children.Select(c => Require<TextBlock>(c, panelName + " item")).ToList();
        }

        private static List<Image> ImageItems(RatingControl rating, string panelName)
        {
            return Panel(rating, panelName).Children.Select(c => Require<Image>(c, panelName + " item")).ToList();
        }

        private static string AssetUri(string fileName)
        {
            return "ms-appx:/Assets/" + fileName;
        }

        private static BitmapImage Bitmap(string fileName)
        {
            return new BitmapImage(new Uri(AssetUri(fileName)));
        }

        // Compares by asset file name: the image URIs used here differ only in their file name, and the scheme part
        // of an ms-appx URI may come back normalized.
        private static void VerifyImage(Image image, string fileName, string what)
        {
            var uri = Require<BitmapImage>(image.Source, what + ": BitmapImage source").UriSource;
            Verify.IsNotNull(uri, what + ": UriSource");
            if (uri != null)
            {
                Verify.IsTrue(uri.ToString().EndsWith("/Assets/" + fileName, StringComparison.OrdinalIgnoreCase), what + ": expected " + fileName + ", actual " + uri);
            }
        }

        private static void VerifyTexts(IList<TextBlock> items, string expected, string what)
        {
            Verify.AreEqual(DefaultMaxRating, items.Count, what + ": item count");
            for (int i = 0; i < items.Count; i++)
            {
                Verify.AreEqual(expected, items[i].Text, what + ": item " + i);
            }
        }

        private static void VerifyGlyphs(RatingControl rating, string glyph, string unsetGlyph, string what)
        {
            VerifyTexts(TextItems(rating, BackgroundPanelName), unsetGlyph, what + ": background glyphs");
            VerifyTexts(TextItems(rating, ForegroundPanelName), glyph, what + ": foreground glyphs");
        }

        private static void VerifyNoItems(RatingControl rating, string what)
        {
            Verify.AreEqual(0, Panel(rating, BackgroundPanelName).Children.Count, what + ": background item count");
            Verify.AreEqual(0, Panel(rating, ForegroundPanelName).Children.Count, what + ": foreground item count");
        }

        // Re-queries the items after the change: every background and foreground glyph uses the font and keeps its glyph.
        private static void VerifyItemsUseFont(RatingControl rating, string font)
        {
            var background = TextItems(rating, BackgroundPanelName);
            var foreground = TextItems(rating, ForegroundPanelName);
            Verify.AreEqual(DefaultMaxRating, background.Count, "Background glyph count after the font change to " + font);
            Verify.AreEqual(DefaultMaxRating, foreground.Count, "Foreground glyph count after the font change to " + font);
            for (int i = 0; i < background.Count; i++)
            {
                Verify.AreEqual(font, background[i].FontFamily.Source, "Background glyph " + i + " font");
                Verify.AreEqual("\uE734", background[i].Text, "Background glyph " + i + " keeps the UnsetGlyph");
            }
            for (int i = 0; i < foreground.Count; i++)
            {
                Verify.AreEqual(font, foreground[i].FontFamily.Source, "Foreground glyph " + i + " font");
                Verify.AreEqual("\uE735", foreground[i].Text, "Foreground glyph " + i + " keeps the Glyph");
            }
        }

        // A set rating shows the first 'filledCount' foreground items fully and clips the others to zero width.
        private static void VerifyFilledItems(IList<UIElement> items, int filledCount, string what)
        {
            Verify.AreEqual(DefaultMaxRating, items.Count, what + ": item count");
            for (int i = 0; i < items.Count; i++)
            {
                var clip = Require<RectangleGeometry>(items[i].Clip, what + ": clip of item " + i);
                if (i < filledCount)
                {
                    Verify.IsTrue(clip.Rect.Height > 0, what + ": item " + i + " clip height " + clip.Rect.Height);
                    VerifyClose(clip.Rect.Height, clip.Rect.Width, what + ": item " + i + " is fully shown");
                }
                else
                {
                    Verify.AreEqual(0.0, clip.Rect.Width, what + ": item " + i + " is hidden");
                }
            }
        }

        private static void VerifyClose(double expected, double actual, string what)
        {
            Verify.IsTrue(Math.Abs(expected - actual) < Tolerance, what + ": expected " + expected + ", actual " + actual);
        }
    }
}
