// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;

using Common;
using Microsoft.UI.Xaml.Tests.MUXControls.InteractionTests.Infra;
using Microsoft.UI.Xaml.Tests.MUXControls.InteractionTests.Common;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;

using Microsoft.Windows.Apps.Test.Automation;
using Microsoft.Windows.Apps.Test.Foundation;
using Microsoft.Windows.Apps.Test.Foundation.Controls;
using Microsoft.Windows.Apps.Test.Foundation.Patterns;
using Microsoft.Windows.Apps.Test.Foundation.Waiters;

namespace Microsoft.UI.Xaml.Tests.MUXControls.InteractionTests
{
    // RatingControl input on the existing "RatingControl Tests" page (arrow keys on a fractional rating, mouse hover over
    // image ratings, mouse clicks and drags that set and clear the rating) and on the "RatingControlCoverage Tests" page
    // (mouse hover over an image rating whose image fallbacks all differ; keys that an app-defined RatingControl subclass
    // marks handled before calling the base implementation). Mouse and keyboard only.
    [TestClass]
    public class RatingControlCoverageInteractionTests
    {
        private const int RatingItemHeight = 32;

        [ClassInitialize]
        [TestProperty("RunAs", "User")]
        [TestProperty("Classification", "Integration")]
        [TestProperty("TestPass:IncludeOnlyOn", "Desktop")]
        public static void ClassInitialize(TestContext testContext)
        {
            TestEnvironment.Initialize(testContext);
        }

        [TestCleanup]
        public void TestCleanup()
        {
            TestCleanupHelper.Cleanup();
        }

        [TestMethod]
        [TestProperty("Description", "Left/Down drop the fraction of a fractional rating and Right/Up move to the next whole star; the change is raised as ValueChanged.")]
        public void CheckRatingInputArrowKeysDropFractionalValue()
        {
            using (var setup = new TestSetupHelper("RatingControl Tests"))
            {
                UIObject rating = FindElement.ByName("TestRatingControl");
                Verify.IsNotNull(rating, "TestRatingControl");
                var rangeValue = new RangeValueImplementation(rating);
                var valueText = new TextBlock(FindElement.ByName("TestTextBlockControl"));

                PressKeyOnFractionalRating(rating, rangeValue, 2.5, Key.Left);
                Verify.AreEqual(2.0, rangeValue.Value, "Left on 2.5 drops the fraction");
                Verify.AreEqual("2", valueText.DocumentText, "ValueChanged after Left on 2.5");

                PressKeyOnFractionalRating(rating, rangeValue, 2.5, Key.Right);
                Verify.AreEqual(3.0, rangeValue.Value, "Right on 2.5 moves to the next whole star");
                Verify.AreEqual("3", valueText.DocumentText, "ValueChanged after Right on 2.5");

                PressKeyOnFractionalRating(rating, rangeValue, 4.5, Key.Up);
                Verify.AreEqual(5.0, rangeValue.Value, "Up on 4.5 moves to the next whole star");
                Verify.AreEqual("5", valueText.DocumentText, "ValueChanged after Up on 4.5");

                PressKeyOnFractionalRating(rating, rangeValue, 1.5, Key.Down);
                Verify.AreEqual(1.0, rangeValue.Value, "Down on 1.5 drops the fraction");
                Verify.AreEqual("1", valueText.DocumentText, "ValueChanged after Down on 1.5");

                PressKeyOnFractionalRating(rating, rangeValue, 3.75, Key.Right);
                Verify.AreEqual(4.0, rangeValue.Value, "Right on 3.75 moves to 4, not 4.75");
                Verify.AreEqual("4", valueText.DocumentText, "ValueChanged after Right on 3.75");

                PressKeyOnFractionalRating(rating, rangeValue, 3.25, Key.Left);
                Verify.AreEqual(3.0, rangeValue.Value, "Left on 3.25 drops the fraction to 3, not 2.25");
                Verify.AreEqual("3", valueText.DocumentText, "ValueChanged after Left on 3.25");
            }
        }

        [TestMethod]
        [TestProperty("Description", "Hovering the mouse over an image rating shows the pointer-over image fallbacks: the placeholder image for an unset rating with a placeholder value, and the set image for a set rating.")]
        public void CheckRatingInputMouseHoverUsesPointerOverImages()
        {
            using (var setup = new TestSetupHelper("RatingControl Tests"))
            {
                // Unset rating with PlaceholderValue 0.5 and only PlaceholderImage/Image: the pointer-over
                // placeholder image falls back to PlaceholderImage (rating_disabled.png). The page's PointerMoved
                // hook checks the foreground image and brush and writes "+" when both match.
                // "-" = wrong image, "/" = right image but wrong foreground brush.
                Verify.AreEqual("+", HoverAndReadCheck("PointerOverPlaceholderImageFallbackRating", "PointerOverPlaceholderImageFallbackTextBlock", null),
                    "Unset rating: the pointer-over foreground image is the PlaceholderImage fallback");

                // Set rating with only Image: the pointer-over image falls back to Image (rating_mouseoverplaceholder.png).
                Verify.AreEqual("+", HoverAndReadCheck("PointerOverImageFallbackRating", "PointerOverImageFallbackTextBlock", 1.0),
                    "Set rating: the pointer-over foreground image is the Image fallback");
            }
        }

        [TestMethod]
        [TestProperty("Description", "A mouse click on a star sets the rating to that star, a second click on the same star clears it back to the placeholder, and a click on the first star sets 1.")]
        public void CheckRatingInputMouseClickSetsAndClearsValue()
        {
            using (var setup = new TestSetupHelper("RatingControl Tests"))
            {
                UIObject rating = FindElement.ByName("TestRatingControl");
                Verify.IsNotNull(rating, "TestRatingControl");
                var rangeValue = new RangeValueImplementation(rating);
                var valueText = new TextBlock(FindElement.ByName("TestTextBlockControl"));
                Verify.AreEqual(0.0, rangeValue.Value, "Precondition: the rating is unset");

                InputHelper.LeftClick(rating, 60, RatingItemHeight / 2);
                Verify.AreEqual(3.0, rangeValue.Value, "A click on the third star sets 3");
                Verify.AreEqual("3", valueText.DocumentText, "ValueChanged reported 3");

                InputHelper.LeftClick(rating, 60, RatingItemHeight / 2);
                Verify.AreEqual(0.0, rangeValue.Value, "A second click on the same star clears the rating");
                Verify.AreEqual("!2.5", valueText.DocumentText, "ValueChanged reported the cleared rating with its placeholder 2.5");

                InputHelper.LeftClick(rating, 12, RatingItemHeight / 2);
                Verify.AreEqual(1.0, rangeValue.Value, "A click on the first star sets 1");
                Verify.AreEqual("1", valueText.DocumentText, "ValueChanged reported 1");
            }
        }

        [TestMethod]
        [TestProperty("Description", "Releasing a mouse drag on the selected star keeps the rating, wherever the drag started; a click in place on the selected star and a drag past the first star still clear it.")]
        public void CheckRatingInputMouseDragToSelectedStarKeepsValue()
        {
            using (var setup = new TestSetupHelper("RatingControl Tests"))
            {
                UIObject rating = FindElement.ByName("TestRatingControl");
                Verify.IsNotNull(rating, "TestRatingControl");
                var rangeValue = new RangeValueImplementation(rating);

                // Offsets from the center of the five-star rating: the center is over the third star.
                int width = rating.BoundingRectangle.Width;
                int firstStar = -(width * 2 / 5);
                int thirdStar = 0;
                int fifthStar = width * 2 / 5;
                int pastStart = -(width * 4 / 5);
                int pastEnd = width * 4 / 5;

                PressMoveReleaseOnRating(rating, rangeValue, 3.0, firstStar, thirdStar);
                Verify.AreEqual(3.0, rangeValue.Value, "A drag from the first star to the selected third star keeps 3");

                PressMoveReleaseOnRating(rating, rangeValue, 3.0, fifthStar, thirdStar);
                Verify.AreEqual(3.0, rangeValue.Value, "A drag from the fifth star to the selected third star keeps 3");

                PressMoveReleaseOnRating(rating, rangeValue, 3.0, thirdStar, fifthStar, thirdStar);
                Verify.AreEqual(3.0, rangeValue.Value, "A drag away from the selected star and back keeps 3");

                PressMoveReleaseOnRating(rating, rangeValue, 5.0, firstStar, pastEnd);
                Verify.AreEqual(5.0, rangeValue.Value, "A drag past the last star keeps the selected maximum");

                PressMoveReleaseOnRating(rating, rangeValue, 5.0, fifthStar, pastEnd);
                Verify.AreEqual(5.0, rangeValue.Value, "A drag from the selected last star past the end keeps 5");

                PressMoveReleaseOnRating(rating, rangeValue, 5.0, fifthStar, pastEnd, fifthStar);
                Verify.AreEqual(5.0, rangeValue.Value, "A drag from the selected last star past the end and back keeps 5");

                PressMoveReleaseOnRating(rating, rangeValue, 3.0, thirdStar, thirdStar);
                Verify.AreEqual(0.0, rangeValue.Value, "A click in place on the selected star clears the rating");

                PressMoveReleaseOnRating(rating, rangeValue, 3.0, thirdStar, pastStart);
                Verify.AreEqual(0.0, rangeValue.Value, "A drag past the first star clears the rating");
            }
        }

        // Sets the rating, then presses the left mouse button at the first horizontal offset from the center of the
        // rating, moves through the others and releases at the last one.
        private static void PressMoveReleaseOnRating(UIObject rating, RangeValueImplementation rangeValue, double value, params int[] offsets)
        {
            rangeValue.SetValue(value);
            Wait.ForIdle();
            Verify.AreEqual(value, rangeValue.Value, "Rating set to " + value + " through the RangeValue pattern");

            InputHelper.LeftMouseButtonDown(rating, offsets[0], 0);
            for (int i = 1; i < offsets.Length - 1; i++)
            {
                InputHelper.MoveMouse(rating, offsets[i], 0);
            }
            InputHelper.LeftMouseButtonUp(rating, offsets[offsets.Length - 1], 0);
        }

        [TestMethod]
        [TestProperty("Description", "With an image rating that has distinct Image, PlaceholderImage and UnsetImage but no pointer-over images, hovering enters the pointer-over visual state and shows PlaceholderImage while the rating is unset (placeholder value) and Image once a value is set; leaving returns to the Placeholder/Set state.")]
        public void CheckRatingInputMouseHoverOnSetImageRatingShowsImage()
        {
            using (var setup = new TestSetupHelper("RatingControlCoverage Tests"))
            {
                UIObject rating = FindElement.ById("CoverageImageRating");
                Verify.IsNotNull(rating, "CoverageImageRating");
                var foreground = new TextBlock(FindElement.ById("CoverageImageRatingForeground"));
                var state = new TextBlock(FindElement.ById("CoverageImageRatingState"));
                var rangeValue = new RangeValueImplementation(rating);
                Verify.AreEqual(0.0, rangeValue.Value, "Precondition: the rating is unset");
                Verify.AreEqual("none", foreground.DocumentText, "Precondition: the pointer is not over the rating");

                // Unset rating with a placeholder value: RatingControl::UpdateRatingItemsAppearance enters the
                // "PointerOverUnselected" state (the "PointerOverPlaceholder" state is only used when there is no
                // placeholder value) and shows the pointer-over-placeholder images, which fall back to PlaceholderImage.
                Verify.AreEqual("rating_placeholder.png", HoverAndReadText(rating, foreground, "none"),
                    "Unset rating with a placeholder value: the pointer-over items fall back to PlaceholderImage");
                Verify.AreEqual("PointerOverUnselected", state.DocumentText,
                    "Unset rating with a placeholder value: hovering enters the pointer-over state");

                MoveAwayAndWaitForText(foreground, "none");
                Verify.AreEqual("Placeholder", state.DocumentText, "Leaving the unset rating returns to the Placeholder state");

                rangeValue.SetValue(2);
                Wait.ForIdle();
                Verify.AreEqual(2.0, rangeValue.Value, "Rating set to 2 through the RangeValue pattern");

                Verify.AreEqual("rating_set.png", HoverAndReadText(rating, foreground, "none"),
                    "Set rating: the pointer-over items fall back to Image, not PlaceholderImage or UnsetImage");
                Verify.AreEqual("PointerOverSet", state.DocumentText, "Set rating: hovering enters the PointerOverSet state");

                MoveAwayAndWaitForText(foreground, "none");
                Verify.AreEqual("Set", state.DocumentText, "Leaving the set rating returns to the Set state");
            }
        }

        [TestMethod]
        [TestProperty("Description", "An app-defined RatingControl whose OnKeyDown or OnPreviewKeyDown override marks a key handled before calling the base implementation keeps its value for Right and End; keys that nothing handled first change it (Right +1 star, End maximum, Home clear).")]
        public void CheckRatingInputKeysHandledBySubclassKeepValue()
        {
            using (var setup = new TestSetupHelper("RatingControlCoverage Tests"))
            {
                UIObject rating = FindElement.ById("KeyHandlingRating");
                Verify.IsNotNull(rating, "KeyHandlingRating");
                var rangeValue = new RangeValueImplementation(rating);
                var handlePreviewKeyDown = new CheckBox(FindElement.ById("HandlePreviewKeyDownCheckBox"));
                var handleKeyDown = new CheckBox(FindElement.ById("HandleKeyDownCheckBox"));
                Verify.AreEqual(2.0, rangeValue.Value, "Precondition: the rating is 2");

                handleKeyDown.Check();
                Wait.ForIdle();
                PressKeyAndVerifyValue(rating, rangeValue, Key.Right, 2.0, "Right marked handled in OnKeyDown leaves the rating at 2");
                PressKeyAndVerifyValue(rating, rangeValue, Key.End, 2.0, "End marked handled in OnKeyDown leaves the rating at 2");
                handleKeyDown.Uncheck();
                Wait.ForIdle();

                handlePreviewKeyDown.Check();
                Wait.ForIdle();
                PressKeyAndVerifyValue(rating, rangeValue, Key.Right, 2.0, "Right marked handled in OnPreviewKeyDown leaves the rating at 2");
                handlePreviewKeyDown.Uncheck();
                Wait.ForIdle();

                PressKeyAndVerifyValue(rating, rangeValue, Key.Right, 3.0, "Right that nothing handled first raises the rating to 3");
                PressKeyAndVerifyValue(rating, rangeValue, Key.End, 5.0, "End that nothing handled first sets the maximum rating");
                PressKeyAndVerifyValue(rating, rangeValue, Key.Home, 0.0, "Home that nothing handled first clears the rating");
            }
        }

        private static void PressKeyAndVerifyValue(UIObject rating, RangeValueImplementation rangeValue, Key key, double expected, string message)
        {
            KeyboardHelper.PressKey(rating, key);
            Wait.ForIdle();
            Verify.AreEqual(expected, rangeValue.Value, message);
        }

        // Hovers the mouse over the center of the rating and returns the page's report once it differs from
        // 'idleText'. The two moves are re-issued a bounded number of times only while no report has been written.
        private static string HoverAndReadText(UIObject rating, TextBlock report, string idleText)
        {
            const int maxAttempts = 5;
            string text = idleText;
            int attempt = 0;
            while (text == idleText && attempt < maxAttempts)
            {
                attempt++;
                InputHelper.MoveMouse(rating, 0, 0);
                InputHelper.MoveMouse(rating, (attempt % 2 == 0) ? -2 : 2, 0);
                Wait.ForIdle();
                text = report.DocumentText;
            }
            Log.Comment("Pointer-over report '" + text + "' after " + attempt + " hover attempt(s).");
            return text;
        }

        // Moves the mouse onto the report text (off the rating) and waits, bounded, until the page reports 'text'.
        private static void MoveAwayAndWaitForText(TextBlock report, string text)
        {
            const int maxAttempts = 5;
            int attempt = 0;
            while (report.DocumentText != text && attempt < maxAttempts)
            {
                attempt++;
                InputHelper.MoveMouse(report, 0, 0);
                Wait.ForIdle();
            }
            Verify.AreEqual(text, report.DocumentText, "The page reports that the pointer left the rating");
        }

        // Sets a fractional rating through the RangeValue pattern (no ValueChanged), then presses the key.
        private static void PressKeyOnFractionalRating(UIObject rating, RangeValueImplementation rangeValue, double start, Key key)
        {
            rangeValue.SetValue(start);
            Wait.ForIdle();
            Verify.AreEqual(start, rangeValue.Value, "Rating set to " + start + " through the RangeValue pattern");

            KeyboardHelper.PressKey(rating, key);
            Wait.ForIdle();
        }

        // Hovers the mouse over the rating (after optionally setting its value) and returns the result the page's
        // PointerMoved hook wrote: "+" when the foreground image and brush match its expectation.
        private static string HoverAndReadCheck(string ratingId, string resultId, double? value)
        {
            UIObject rating = FindElement.ById(ratingId);
            Verify.IsNotNull(rating, ratingId);
            InputHelper.ScrollToElement(rating);

            var result = new TextBlock(FindElement.ById(resultId));
            Verify.AreEqual("^", result.DocumentText, ratingId + ": no pointer-over check has run yet");

            if (value.HasValue)
            {
                var rangeValue = new RangeValueImplementation(rating);
                rangeValue.SetValue(value.Value);
                Wait.ForIdle();
                Verify.AreEqual(value.Value, rangeValue.Value, ratingId + ": rating set through the RangeValue pattern");
            }

            // Two moves inside the star: the first enters the rating, the second raises PointerMoved while over it.
            // If no check has run yet (text still "^"), the move did not register; the moves are re-issued a
            // bounded number of times. Retrying stops as soon as the hook has written any result, so a wrong
            // result ("-" or "/") is reported, not retried away.
            const int maxAttempts = 5;
            int attempt = 0;
            string check = "^";
            while (check == "^" && attempt < maxAttempts)
            {
                attempt++;
                InputHelper.MoveMouse(rating, 0, 0);
                InputHelper.MoveMouse(rating, (attempt % 2 == 0) ? -2 : 2, 0);
                Wait.ForIdle();
                check = result.DocumentText;
            }
            Log.Comment(ratingId + ": pointer-over check result '" + check + "' after " + attempt + " hover attempt(s).");

            // Move the mouse away so later checks start without hover.
            InputHelper.MoveMouse(result, 0, 0);
            return check;
        }
    }
}
