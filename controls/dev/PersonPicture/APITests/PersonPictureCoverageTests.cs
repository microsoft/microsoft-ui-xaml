// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using System.Globalization;
using System.Runtime.InteropServices.WindowsRuntime;
using System.Threading;
using System.Threading.Tasks;
using Windows.ApplicationModel.Contacts;
using Windows.Foundation;
using Windows.Graphics.Imaging;
using Windows.Storage.Streams;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Media;
using Microsoft.UI.Xaml.Media.Imaging;
using Microsoft.UI.Xaml.Shapes;
using MUXControlsTestApp.Utilities;
using Common;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    // Additional PersonPicture coverage: badge precedence on a loaded control, plural automation names and the
    // asynchronous contact-picture pipeline (decoding, identity tracking, cancellation, failures).
    // The existing PersonPictureTests only set badge properties on controls that were never loaded and only
    // use real images through the interaction test page.
    [TestClass]
    public partial class PersonPictureCoverageTests : ApiTestBase
    {
        private const int ImageLoadTimeoutMs = 15000;
        private const int AbsenceWindowMs = 1500;
        private const int PollIntervalMs = 25;

        // Scenario: on a loaded PersonPicture set BadgeGlyph, BadgeNumber, BadgeImageSource in turn, then clear them in
        //     reverse priority order and finish with a negative and a 3-digit BadgeNumber.
        // Expected: the image wins over the number, which wins over the glyph; each badge kind selects its VSM state
        //     (BadgeWithImageSource / BadgeWithoutImageSource / NoBadge), shows the badge grid only while a badge exists,
        //     fills the badging ellipse with the image only for the image badge, shows "99+" above 99, and the UIA
        //     name follows number > icon > plain name. A non-positive number shows no badge, even when a glyph is set.
        // Failure means: PersonPicture::UpdateBadge picks the wrong badge kind, or UpdateBadgeNumber / UpdateBadgeGlyph /
        //     UpdateBadgeImageSource leave stale glyph/number/image visuals or VSM state behind.
        [TestMethod]
        public void VerifyBadgeImageGlyphAndNumberPrecedenceOnLoadedControl()
        {
            PersonPicture personPicture = null;
            RunOnUIThread.Execute(() =>
            {
                personPicture = new PersonPicture { DisplayName = "Jane Smith" };
                Content = personPicture;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var badgeGrid = VisualTreeUtils.FindVisualChildByName(personPicture, "BadgeGrid") as Grid;
                var badgingEllipse = VisualTreeUtils.FindVisualChildByName(personPicture, "BadgingEllipse") as Ellipse;
                var badgeNumberTextBlock = VisualTreeUtils.FindVisualChildByName(personPicture, "BadgeNumberTextBlock") as TextBlock;
                var badgeGlyphIcon = VisualTreeUtils.FindVisualChildByName(personPicture, "BadgeGlyphIcon") as FontIcon;
                Verify.IsNotNull(badgeGrid, "The template should contain BadgeGrid.");
                Verify.IsNotNull(badgingEllipse, "The badging ellipse part should be realized by the control.");
                Verify.IsNotNull(badgeNumberTextBlock, "The badge number text block part should be realized by the control.");
                Verify.IsNotNull(badgeGlyphIcon, "The badge glyph icon part should be realized by the control.");
                if (badgeGrid == null || badgingEllipse == null || badgeNumberTextBlock == null || badgeGlyphIcon == null)
                {
                    return;
                }

                Verify.AreEqual("NoBadge", GetBadgeState(personPicture), "A control without badge properties shows no badge.");
                Verify.AreEqual(Visibility.Collapsed, badgeGrid.Visibility);
                Verify.AreEqual("Jane Smith", AutomationProperties.GetName(personPicture));

                // Glyph only.
                personPicture.BadgeGlyph = "\uE765";
                Verify.AreEqual("BadgeWithoutImageSource", GetBadgeState(personPicture), "A glyph badge is a badge without an image source.");
                Verify.AreEqual("\uE765", badgeGlyphIcon.Glyph);
                Verify.AreEqual(Visibility.Visible, badgeGrid.Visibility);
                Verify.AreEqual("Jane Smith, icon", AutomationProperties.GetName(personPicture));

                // A number outranks the glyph.
                personPicture.BadgeNumber = 5;
                Verify.AreEqual("BadgeWithoutImageSource", GetBadgeState(personPicture));
                Verify.AreEqual("5", badgeNumberTextBlock.Text);
                Verify.AreEqual(Visibility.Visible, badgeGrid.Visibility);
                Verify.AreEqual("Jane Smith, 5 items", AutomationProperties.GetName(personPicture));

                // An image outranks both. The badging ellipse is filled with an ImageBrush showing exactly that image.
                // The image has no UriSource on purpose: on the VM, changing BadgeNumber/BadgeGlyph while the badge image is a
                // BitmapImage WITH a UriSource throws E_FAIL from PersonPicture (see the product concern PC-1); this test
                // does not rely on or pin that behaviour.
                var badgeImage = new BitmapImage();
                personPicture.BadgeImageSource = badgeImage;
                Verify.AreEqual("BadgeWithImageSource", GetBadgeState(personPicture));
                Verify.AreEqual(Visibility.Visible, badgeGrid.Visibility);
                var imageBrush = badgingEllipse.Fill as ImageBrush;
                Verify.IsNotNull(imageBrush, "The image badge fills the badging ellipse with an ImageBrush.");
                if (imageBrush != null)
                {
                    Verify.IsTrue(ReferenceEquals(badgeImage, imageBrush.ImageSource), "The brush must show the BadgeImageSource.");
                }

                Verify.AreEqual("Jane Smith, 5 items", AutomationProperties.GetName(personPicture), "A positive number still names the badge.");

                // Dropping the number keeps the image badge and names it as an icon.
                personPicture.BadgeNumber = 0;
                Verify.AreEqual("BadgeWithImageSource", GetBadgeState(personPicture));
                Verify.AreEqual("Jane Smith, icon", AutomationProperties.GetName(personPicture));

                // Clearing the image falls back to the glyph and removes the image fill.
                personPicture.BadgeImageSource = null;
                Verify.AreEqual("BadgeWithoutImageSource", GetBadgeState(personPicture));
                Verify.AreEqual("\uE765", badgeGlyphIcon.Glyph);
                Verify.IsNull(badgingEllipse.Fill, "Leaving the image state must remove the image fill.");
                Verify.AreEqual(Visibility.Visible, badgeGrid.Visibility);

                // Clearing the glyph removes the badge entirely and clears the glyph and number visuals.
                personPicture.BadgeGlyph = "";
                Verify.AreEqual("NoBadge", GetBadgeState(personPicture));
                Verify.AreEqual("", badgeGlyphIcon.Glyph);
                Verify.AreEqual("", badgeNumberTextBlock.Text);
                Verify.AreEqual(Visibility.Collapsed, badgeGrid.Visibility);
                Verify.AreEqual("Jane Smith", AutomationProperties.GetName(personPicture));

                // Non-zero but non-positive numbers show no badge and no text.
                personPicture.BadgeNumber = 7;
                Verify.AreEqual("7", badgeNumberTextBlock.Text);
                personPicture.BadgeNumber = -3;
                Verify.AreEqual("NoBadge", GetBadgeState(personPicture), "A negative number is not a badge.");
                Verify.AreEqual("", badgeNumberTextBlock.Text);
                Verify.AreEqual(Visibility.Collapsed, badgeGrid.Visibility);
                Verify.AreEqual("Jane Smith", AutomationProperties.GetName(personPicture), "A negative number does not name the badge.");

                // Three digits are clamped to "99+".
                personPicture.BadgeNumber = 150;
                Verify.AreEqual("BadgeWithoutImageSource", GetBadgeState(personPicture));
                Verify.AreEqual("99+", badgeNumberTextBlock.Text);
                Verify.AreEqual("Jane Smith, 150 items", AutomationProperties.GetName(personPicture));
                personPicture.BadgeNumber = 99;
                Verify.AreEqual("99", badgeNumberTextBlock.Text, "99 is the last number shown unabbreviated.");
                personPicture.BadgeNumber = 100;
                Verify.AreEqual("99+", badgeNumberTextBlock.Text, "100 is the first abbreviated number.");

                // A non-zero number takes the number branch even when it is not positive, so a negative number hides a glyph badge too.
                personPicture.BadgeNumber = 0;
                personPicture.BadgeGlyph = "\uE765";
                Verify.AreEqual("BadgeWithoutImageSource", GetBadgeState(personPicture), "A glyph alone shows the glyph badge.");
                Verify.AreEqual(Visibility.Visible, badgeGrid.Visibility);
                personPicture.BadgeNumber = -3;
                Verify.AreEqual("NoBadge", GetBadgeState(personPicture), "A non-positive number outranks the glyph and shows no badge.");
                Verify.AreEqual("", badgeNumberTextBlock.Text);
                Verify.AreEqual(Visibility.Collapsed, badgeGrid.Visibility);
            });
        }

        // Scenario: set BadgeImageSource on a PersonPicture that has no template yet, then put it in the tree.
        // Expected: the image only names the badge ("Person, icon") while there is no template; once the template is
        //     applied the same image appears as the image badge.
        // Failure means: PersonPicture::UpdateBadgeImageSource touches missing template parts instead of returning, or
        //     OnApplyTemplate no longer re-evaluates the badge for properties that were set before the template existed.
        [TestMethod]
        public void VerifyBadgeImageSourceIsIgnoredBeforeTemplateIsApplied()
        {
            PersonPicture personPicture = null;
            BitmapImage badgeImage = null;

            RunOnUIThread.Execute(() =>
            {
                personPicture = new PersonPicture();
                badgeImage = new BitmapImage();
                personPicture.BadgeImageSource = badgeImage;

                Verify.IsTrue(ReferenceEquals(badgeImage, personPicture.BadgeImageSource));
                Verify.AreEqual("Person, icon", AutomationProperties.GetName(personPicture), "Without a template the image only names the badge.");

                Content = personPicture;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("BadgeWithImageSource", GetBadgeState(personPicture), "Applying the template must show the image badge.");
                var badgingEllipse = VisualTreeUtils.FindVisualChildByName(personPicture, "BadgingEllipse") as Ellipse;
                Verify.IsNotNull(badgingEllipse);
                if (badgingEllipse == null)
                {
                    return;
                }

                var imageBrush = badgingEllipse.Fill as ImageBrush;
                Verify.IsNotNull(imageBrush, "The image badge fills the badging ellipse with an ImageBrush.");
                if (imageBrush != null)
                {
                    Verify.IsTrue(ReferenceEquals(badgeImage, imageBrush.ImageSource));
                }
            });
        }

        // Scenario: for every plural class of the badge-item resource (1, 2, 3-4, 5-10, 11-19, x1, x2-x4, other) set
        //     BadgeNumber and read the UIA name; then override the unit with BadgeText.
        // Expected: "<name>, N item" for 1 and "<name>, N items" otherwise (en-US); BadgeText replaces "items".
        // Failure means: PersonPicture::GetLocalizedPluralBadgeItemStringResource selects a missing/wrong resource for a
        //     plural class (e.g. 21/31/101 or 22-24/32-34), so the badge count would be announced incorrectly.
        [TestMethod]
        public void VerifyBadgeNumberAutomationNameForEveryPluralClass()
        {
            RunOnUIThread.Execute(() =>
            {
                var personPicture = new PersonPicture { DisplayName = "Pat Lee" };

                foreach (int number in new[] { 1, 2, 3, 4, 5, 10, 11, 19, 20, 21, 22, 24, 25, 31, 32, 34, 40, 41, 100, 101, 102, 111, 1234 })
                {
                    personPicture.BadgeNumber = number;
                    string expected = number == 1
                        ? "Pat Lee, 1 item"
                        : "Pat Lee, " + number.ToString(CultureInfo.InvariantCulture) + " items";
                    Verify.AreEqual(expected, AutomationProperties.GetName(personPicture), "BadgeNumber " + number);
                }

                personPicture.BadgeText = "apples";
                personPicture.BadgeNumber = 21;
                Verify.AreEqual("Pat Lee, 21 apples", AutomationProperties.GetName(personPicture), "BadgeText overrides the unit for every plural class.");
            });
        }

        // Scenario: assign a contact whose Thumbnail is a landscape (40x20) PNG, replace it by contacts with the same
        //     Id, a different Id, no picture, and two contacts without Id.
        // Expected: the Thumbnail is loaded and decoded at logical size with only the SHORTER side constrained to the
        //     control size (landscape: height, portrait: width); a contact with the same Id keeps the previous picture
        //     visible while the new one loads; a different Id (or two Id-less contacts) clears the picture at once;
        //     a contact without a picture clears it.
        // Failure means: PersonPicture::UpdateControlForContact ignores Contact.Thumbnail, distorts the decode size, or
        //     OnContactChanged mis-detects "new contact", so a stale person's photo would linger or flash.
        [TestMethod]
        public void VerifyContactThumbnailDecodesShorterSideAndTracksContactIdentity()
        {
            PersonPicture personPicture = null;
            RunOnUIThread.Execute(() =>
            {
                personPicture = new PersonPicture { Width = 60, Height = 60 };
                Content = personPicture;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            Log.Comment("Landscape thumbnail: the height is constrained, the decoder chooses the width.");
            RunOnUIThread.Execute(() =>
            {
                personPicture.Contact = new Contact { Id = "contact-1", Thumbnail = CreatePngReference(40, 20) };
            });
            Verify.IsTrue(WaitForCondition(() => IsDecodedWith(personPicture, expectedDecodeHeight: 60, expectedDecodeWidth: 0)),
                "A landscape thumbnail should be shown with DecodePixelHeight = control height.");
            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("Photo", GetCommonState(personPicture), "A loaded picture selects the Photo state.");
                var bitmap = GetImageBitmap(personPicture);
                Verify.IsNotNull(bitmap);
                if (bitmap != null)
                {
                    Verify.AreEqual(DecodePixelType.Logical, bitmap.DecodePixelType);
                }
            });

            Log.Comment("Same Id: the old picture stays while the new one loads, then the portrait picture replaces it.");
            bool keptOldPicture = false;
            RunOnUIThread.Execute(() =>
            {
                personPicture.Contact = new Contact { Id = "contact-1", Thumbnail = CreatePngReference(20, 40) };
                keptOldPicture = GetImageBitmap(personPicture) != null;
            });
            Verify.IsTrue(keptOldPicture, "A contact with the same Id must not clear the picture while its replacement loads.");
            Verify.IsTrue(WaitForCondition(() => IsDecodedWith(personPicture, expectedDecodeHeight: 0, expectedDecodeWidth: 60)),
                "A portrait thumbnail should be shown with DecodePixelWidth = control width.");

            Log.Comment("Different Id: the picture of the previous person is cleared immediately.");
            bool clearedForNewId = false;
            RunOnUIThread.Execute(() =>
            {
                personPicture.Contact = new Contact { Id = "contact-2", Thumbnail = CreatePngReference(40, 20) };
                clearedForNewId = GetImageBitmap(personPicture) == null;
            });
            Verify.IsTrue(clearedForNewId, "A contact with a different Id must clear the previous person's picture at once.");
            Verify.IsTrue(WaitForCondition(() => IsDecodedWith(personPicture, expectedDecodeHeight: 60, expectedDecodeWidth: 0)),
                "The new person's picture should load.");

            Log.Comment("A contact without any picture clears the picture.");
            RunOnUIThread.Execute(() =>
            {
                personPicture.Contact = new Contact { Id = "contact-3" };
                Verify.IsNull(GetImageBitmap(personPicture));
                Verify.AreEqual("NoPhotoOrInitials", GetCommonState(personPicture));
            });

            Log.Comment("Two contacts without Id cannot be told apart, so the second one is a new contact.");
            RunOnUIThread.Execute(() =>
            {
                personPicture.Contact = new Contact { Thumbnail = CreatePngReference(40, 20) };
            });
            Verify.IsTrue(WaitForCondition(() => IsDecodedWith(personPicture, expectedDecodeHeight: 60, expectedDecodeWidth: 0)),
                "An Id-less contact's picture should load.");
            bool clearedForIdlessContact = false;
            RunOnUIThread.Execute(() =>
            {
                personPicture.Contact = new Contact { Thumbnail = CreatePngReference(40, 20) };
                clearedForIdlessContact = GetImageBitmap(personPicture) == null;
            });
            Verify.IsTrue(clearedForIdlessContact, "Two contacts without Id are treated as different contacts.");
            Verify.IsTrue(WaitForCondition(() => IsDecodedWith(personPicture, expectedDecodeHeight: 60, expectedDecodeWidth: 0)),
                "The second Id-less contact's picture should load.");
        }

        // Scenario: start loading a contact picture whose stream never opens, then replace the contact by one without
        //     a picture; finally give the control a contact with a real picture.
        // Expected: the pending open is cancelled by the control, the abandoned load never shows an image, and the
        //     control still loads the next contact's picture.
        // Failure means: PersonPicture::UpdateControlForContact no longer cancels a pending load, so a slow load of a
        //     previous contact could later overwrite the new contact's picture; or the cancelled path breaks later loads.
        [TestMethod]
        public void VerifyReplacingContactCancelsPendingPictureLoad()
        {
            PersonPicture personPicture = null;
            var pendingPicture = new PendingStreamReference();

            RunOnUIThread.Execute(() =>
            {
                personPicture = new PersonPicture { Width = 60, Height = 60 };
                Content = personPicture;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                personPicture.Contact = new Contact { Id = "slow", Thumbnail = pendingPicture };
            });
            Verify.IsTrue(pendingPicture.Opened.WaitOne(ImageLoadTimeoutMs), "The control should start opening the contact's picture.");
            Verify.IsFalse(pendingPicture.CancelObserved.WaitOne(0), "Nothing cancels the load before the contact is replaced.");

            RunOnUIThread.Execute(() =>
            {
                personPicture.Contact = new Contact { Id = "fast" };
            });
            Verify.IsTrue(pendingPicture.CancelObserved.WaitOne(ImageLoadTimeoutMs), "Replacing the contact must cancel the pending picture load.");

            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() =>
            {
                Verify.IsNull(GetImageBitmap(personPicture), "A cancelled load must not show an image.");
                Verify.AreEqual("NoPhotoOrInitials", GetCommonState(personPicture));
            });

            RunOnUIThread.Execute(() =>
            {
                personPicture.Contact = new Contact { Id = "next", Thumbnail = CreatePngReference(40, 20) };
            });
            Verify.IsTrue(WaitForCondition(() => IsDecodedWith(personPicture, expectedDecodeHeight: 60, expectedDecodeWidth: 0)),
                "The control must still load pictures after a cancelled load.");
        }

        // Scenario: a contact whose picture stream cannot be opened (the open operation fails); wait long enough for the
        //     load to finish, then load a good picture.
        // Expected: no image is ever shown for the failing contact, the control stays in its no-photo state and still
        //     loads a good picture afterwards.
        // Failure means: PersonPicture::LoadImageAsync shows a half-loaded image, leaves the read state dangling after
        //     a failed open, or lets the failure break later loads.
        [TestMethod]
        public void VerifyContactPictureLoadFailuresLeaveNoImage()
        {
            PersonPicture personPicture = null;
            var failingPicture = new FailingStreamReference();

            RunOnUIThread.Execute(() =>
            {
                personPicture = new PersonPicture { Width = 60, Height = 60 };
                Content = personPicture;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                personPicture.Contact = new Contact { Id = "broken", SourceDisplayPicture = failingPicture };
            });
            Verify.IsTrue(failingPicture.Opened.WaitOne(ImageLoadTimeoutMs), "The control should try to open the picture.");
            Verify.IsFalse(WaitForCondition(() => GetImageBitmap(personPicture) != null, AbsenceWindowMs),
                "A failed open must not produce an image.");
            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("NoPhotoOrInitials", GetCommonState(personPicture));
            });

            Log.Comment("A successful contact after the failure.");
            RunOnUIThread.Execute(() =>
            {
                personPicture.Contact = new Contact { Id = "good", Thumbnail = CreatePngReference(40, 20) };
            });
            Verify.IsTrue(WaitForCondition(() => IsDecodedWith(personPicture, expectedDecodeHeight: 60, expectedDecodeWidth: 0)),
                "A failed load must not break later loads.");
        }

        // Scenario: a contact whose picture opens as a stream the image decoder cannot accept: (1) a stream whose size
        //     exceeds 4 GiB (BitmapImage.SetSourceAsync rejects it synchronously with E_INVALIDARG, BitmapSource_Partial.cpp:156-160)
        //     and (2) a stream whose reads fail (the SetSourceAsync action completes with an error,
        //     BitmapSource_Partial.cpp:103-106); wait long enough for each load to finish, then load a good picture.
        // Expected: neither stream shows an image, nothing crashes, and the control still loads a good picture.
        // Failure means: PersonPicture::LoadImageAsync propagates the decoder's E_INVALIDARG (crashing the app), shows a
        //     half-loaded image after a failed read, or leaves state behind that breaks later loads.
        // Note: random/empty image bytes are deliberately not used: the stream is then read successfully and the
        //     decode failure is reported later by the image (ImageFailed), which PersonPicture does not observe.
        [TestMethod]
        public void VerifyContactPictureStreamProblemsLeaveNoImage()
        {
            PersonPicture personPicture = null;

            RunOnUIThread.Execute(() =>
            {
                personPicture = new PersonPicture { Width = 60, Height = 60 };
                Content = personPicture;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            foreach (var scenario in new[]
            {
                new { Name = "oversized stream", Reference = new ProblemStreamReference(size: 5UL * 1024 * 1024 * 1024) },
                new { Name = "failing reads", Reference = new ProblemStreamReference(size: 16) },
            })
            {
                Log.Comment("Contact picture stream: {0}.", scenario.Name);
                RunOnUIThread.Execute(() =>
                {
                    personPicture.Contact = new Contact { Id = "problem-" + scenario.Name, Thumbnail = scenario.Reference };
                });
                Verify.IsTrue(scenario.Reference.Opened.WaitOne(ImageLoadTimeoutMs), "The control should open the picture (" + scenario.Name + ").");
                Verify.IsFalse(WaitForCondition(() => GetImageBitmap(personPicture) != null, AbsenceWindowMs),
                    "A problem stream (" + scenario.Name + ") must not produce an image.");
                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual("NoPhotoOrInitials", GetCommonState(personPicture));
                });
            }

            Log.Comment("A good picture afterwards.");
            RunOnUIThread.Execute(() =>
            {
                personPicture.Contact = new Contact { Id = "good", Thumbnail = CreatePngReference(40, 20) };
            });
            Verify.IsTrue(WaitForCondition(() => IsDecodedWith(personPicture, expectedDecodeHeight: 60, expectedDecodeWidth: 0)),
                "A stream problem must not break later loads.");
        }

        // Scenario: start loading a contact picture whose stream never opens, then remove the PersonPicture from the tree.
        // Expected: unloading the control cancels the pending picture load.
        // Failure means: PersonPicture::OnUnloaded stops cancelling the in-flight read, which would then complete
        //     against an unloaded control.
        [TestMethod]
        public void VerifyUnloadingControlCancelsPendingPictureLoad()
        {
            PersonPicture personPicture = null;
            var pendingPicture = new PendingStreamReference();
            var unloaded = new ManualResetEvent(false);

            RunOnUIThread.Execute(() =>
            {
                personPicture = new PersonPicture { Width = 60, Height = 60 };
                personPicture.Unloaded += (sender, args) => unloaded.Set();
                Content = personPicture;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                personPicture.Contact = new Contact { Id = "slow", Thumbnail = pendingPicture };
            });
            Verify.IsTrue(pendingPicture.Opened.WaitOne(ImageLoadTimeoutMs), "The control should start opening the contact's picture.");
            Verify.IsFalse(pendingPicture.CancelObserved.WaitOne(0), "Nothing cancels the load while the control is in the tree.");

            RunOnUIThread.Execute(() =>
            {
                Content = null;
            });
            Verify.IsTrue(unloaded.WaitOne(ImageLoadTimeoutMs), "Removing the control from the tree should raise Unloaded.");
            Verify.IsTrue(pendingPicture.CancelObserved.WaitOne(ImageLoadTimeoutMs), "Unloading the control must cancel the pending picture load.");
        }

        // Returns the name of the current state of the template's BadgeStates group.
        private static string GetBadgeState(PersonPicture personPicture)
        {
            return GetStateOfGroup(personPicture, "BadgeStates");
        }

        private static string GetCommonState(PersonPicture personPicture)
        {
            return GetStateOfGroup(personPicture, "CommonStates");
        }

        private static string GetStateOfGroup(PersonPicture personPicture, string groupName)
        {
            var rootGrid = VisualTreeUtils.FindVisualChildByName(personPicture, "RootGrid");
            Verify.IsNotNull(rootGrid, "The template should contain RootGrid.");
            if (rootGrid == null)
            {
                return null;
            }

            foreach (var group in VisualStateManager.GetVisualStateGroups(rootGrid))
            {
                if (group.Name == groupName)
                {
                    return group.CurrentState == null ? null : group.CurrentState.Name;
                }
            }

            Verify.Fail("The template should contain the " + groupName + " visual state group.");
            return null;
        }

        // The image currently shown by the control, or null (the template settings' ActualImageBrush is the only public
        // surface for it; it has no change notification, hence the polling helper below).
        private static BitmapImage GetImageBitmap(PersonPicture personPicture)
        {
            var brush = personPicture.TemplateSettings.ActualImageBrush;
            return brush == null ? null : brush.ImageSource as BitmapImage;
        }

        private static bool IsDecodedWith(PersonPicture personPicture, int expectedDecodeHeight, int expectedDecodeWidth)
        {
            var bitmap = GetImageBitmap(personPicture);
            return bitmap != null && bitmap.DecodePixelHeight == expectedDecodeHeight && bitmap.DecodePixelWidth == expectedDecodeWidth;
        }

        // PersonPicture exposes no event for "the picture finished loading", so poll on the UI thread until the
        // condition holds or the timeout elapses.
        private static bool WaitForCondition(Func<bool> condition, int timeoutMs = ImageLoadTimeoutMs)
        {
            var deadline = DateTime.UtcNow.AddMilliseconds(timeoutMs);
            using (var pause = new ManualResetEvent(false))
            {
                while (true)
                {
                    bool satisfied = false;
                    RunOnUIThread.Execute(() => satisfied = condition());
                    if (satisfied)
                    {
                        return true;
                    }

                    if (DateTime.UtcNow >= deadline)
                    {
                        return false;
                    }

                    pause.WaitOne(PollIntervalMs);
                }
            }
        }

        private static IRandomAccessStreamReference CreatePngReference(uint width, uint height)
        {
            var pixels = new byte[width * height * 4];
            for (int i = 0; i < pixels.Length; i += 4)
            {
                pixels[i] = 0x20;     // B
                pixels[i + 1] = 0x90; // G
                pixels[i + 2] = 0xE0; // R
                pixels[i + 3] = 0xFF; // A
            }

            var stream = new InMemoryRandomAccessStream();
            var encoder = BitmapEncoder.CreateAsync(BitmapEncoder.PngEncoderId, stream).AsTask().GetAwaiter().GetResult();
            encoder.SetPixelData(BitmapPixelFormat.Bgra8, BitmapAlphaMode.Ignore, width, height, 96, 96, pixels);
            encoder.FlushAsync().AsTask().GetAwaiter().GetResult();
            stream.Seek(0);
            return RandomAccessStreamReference.CreateFromStream(stream);
        }

        // A picture reference that opens fine but hands out a stream the image decoder cannot use: either a stream whose size
        // exceeds 4 GiB (rejected synchronously by SetSourceAsync) or a small stream whose reads fail.
        private sealed partial class ProblemStreamReference : IRandomAccessStreamReference
        {
            private readonly ulong size;

            public ProblemStreamReference(ulong size)
            {
                this.size = size;
            }

            public ManualResetEvent Opened { get; } = new ManualResetEvent(false);

            public IAsyncOperation<IRandomAccessStreamWithContentType> OpenReadAsync()
            {
                Opened.Set();
                return AsyncInfo.Run<IRandomAccessStreamWithContentType>(cancellationToken =>
                    Task.FromResult<IRandomAccessStreamWithContentType>(new ProblemStream(size)));
            }
        }

        private sealed partial class ProblemStream : IRandomAccessStreamWithContentType
        {
            private readonly ulong size;

            public ProblemStream(ulong size)
            {
                this.size = size;
            }

            public string ContentType => "image/png";

            public bool CanRead => true;

            public bool CanWrite => false;

            public ulong Position => 0;

            public ulong Size
            {
                get => size;
                set => throw new NotSupportedException();
            }

            public IInputStream GetInputStreamAt(ulong position) => this;

            public IOutputStream GetOutputStreamAt(ulong position) => throw new NotSupportedException();

            public void Seek(ulong position)
            {
            }

            public IRandomAccessStream CloneStream() => this;

            public IAsyncOperationWithProgress<IBuffer, uint> ReadAsync(IBuffer buffer, uint count, InputStreamOptions options)
            {
                return AsyncInfo.Run<IBuffer, uint>((cancellationToken, progress) =>
                    Task.FromException<IBuffer>(new global::System.IO.IOException("The picture cannot be read.")));
            }

            public IAsyncOperationWithProgress<uint, uint> WriteAsync(IBuffer buffer) => throw new NotSupportedException();

            public IAsyncOperation<bool> FlushAsync() => throw new NotSupportedException();

            public void Dispose()
            {
            }
        }

        // A picture reference whose open operation stays pending until the control cancels it.
        private sealed partial class PendingStreamReference : IRandomAccessStreamReference
        {
            public ManualResetEvent Opened { get; } = new ManualResetEvent(false);
            public ManualResetEvent CancelObserved { get; } = new ManualResetEvent(false);

            public IAsyncOperation<IRandomAccessStreamWithContentType> OpenReadAsync()
            {
                Opened.Set();
                return AsyncInfo.Run<IRandomAccessStreamWithContentType>(async cancellationToken =>
                {
                    try
                    {
                        await Task.Delay(Timeout.Infinite, cancellationToken);
                    }
                    catch (OperationCanceledException)
                    {
                        CancelObserved.Set();
                        throw;
                    }

                    return null;
                });
            }
        }

        // A picture reference whose open operation fails.
        private sealed partial class FailingStreamReference : IRandomAccessStreamReference
        {
            public ManualResetEvent Opened { get; } = new ManualResetEvent(false);

            public IAsyncOperation<IRandomAccessStreamWithContentType> OpenReadAsync()
            {
                Opened.Set();
                return AsyncInfo.Run<IRandomAccessStreamWithContentType>(cancellationToken =>
                    Task.FromException<IRandomAccessStreamWithContentType>(new InvalidOperationException("The picture cannot be opened.")));
            }
        }
    }
}
