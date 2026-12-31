// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using System.IO;
using System.Reflection;
using System.Threading;
using Windows.ApplicationModel.Contacts;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Media;
using Microsoft.UI.Xaml.Media.Imaging;
using MUXControlsTestApp.Utilities;
using Common;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    [TestClass]
    public class PersonPictureTests : ApiTestBase
    {
        [TestMethod]
        public void VerifyDefaultsAndBasicSetting()
        {
            RunOnUIThread.Execute(() =>
            {
                PersonPicture personPicture = new PersonPicture();
                Verify.IsNotNull(personPicture);

                // Confirm initial dependency property values
                Verify.AreEqual(personPicture.BadgeGlyph, "");
                Verify.AreEqual(personPicture.BadgeNumber, 0);
                Verify.AreEqual(personPicture.IsGroup, false);
                Verify.AreEqual(personPicture.PreferSmallImage, false);
                Verify.AreEqual(personPicture.ProfilePicture, null);
                Verify.AreEqual(personPicture.Contact, null);
                Verify.AreEqual(personPicture.DisplayName, "");
                Verify.AreEqual(personPicture.Initials, "");

                // Now verify setting/retrieving the parameters
                personPicture.BadgeGlyph = "\uE765";
                Verify.AreEqual(personPicture.BadgeGlyph, "\uE765");
                personPicture.BadgeNumber = 10;
                Verify.AreEqual(personPicture.BadgeNumber, 10);
                personPicture.IsGroup = true;
                Verify.AreEqual(personPicture.IsGroup, true);
                personPicture.PreferSmallImage = true;
                Verify.AreEqual(personPicture.PreferSmallImage, true);
                personPicture.DisplayName = "Some Name";
                Verify.AreEqual(personPicture.DisplayName, "Some Name");
                personPicture.Initials = "MS";
                Verify.AreEqual(personPicture.Initials, "MS");

                Contact contact = new Contact();
                contact.FirstName = "FirstName";
                personPicture.Contact = contact;
                Verify.AreEqual(personPicture.Contact.FirstName, "FirstName");

                ImageSource imageSrc = new BitmapImage(new Uri("ms-appx:/Assets/StoreLogo.png"));
                personPicture.ProfilePicture = imageSrc;
                Verify.IsNotNull(personPicture.ProfilePicture);
            });
        }

        [TestMethod]
        public void VerifyAutomationName()
        {
            RunOnUIThread.Execute(() =>
            {
                PersonPicture personPicture = new PersonPicture();
                Verify.IsNotNull(personPicture);

                // Set properties and ensure that the AutomationName updates accordingly
                personPicture.Initials = "AB";
                String automationName = AutomationProperties.GetName(personPicture);
                Verify.AreEqual(automationName, "AB");

                personPicture.DisplayName = "Jane Smith";
                automationName = AutomationProperties.GetName(personPicture);
                Verify.AreEqual(automationName, "Jane Smith");

                Contact contact = new Contact();
                contact.FirstName = "John";
                contact.LastName = "Doe";
                personPicture.Contact = contact;
                automationName = AutomationProperties.GetName(personPicture);
                Verify.AreEqual(automationName, "John Doe");

                personPicture.IsGroup = true;
                automationName = AutomationProperties.GetName(personPicture);
                Verify.AreEqual(automationName, "Group");
                personPicture.IsGroup = false;

                personPicture.BadgeGlyph = "\uE765";
                automationName = AutomationProperties.GetName(personPicture);
                Verify.AreEqual(automationName, "John Doe, icon");

                personPicture.BadgeText = "Skype";
                automationName = AutomationProperties.GetName(personPicture);
                Verify.AreEqual(automationName, "John Doe, Skype");
                personPicture.BadgeText = "";

                personPicture.BadgeNumber = 5;
                automationName = AutomationProperties.GetName(personPicture);
                Verify.AreEqual(automationName, "John Doe, 5 items");

                personPicture.BadgeText = "direct reports";
                automationName = AutomationProperties.GetName(personPicture);
                Verify.AreEqual(automationName, "John Doe, 5 direct reports");
            });
        }
        
        // XamlControlsXamlMetaDataProvider does not exist in the OS repo,
        // so we can't execute this test as authored there.
        [TestMethod]
        public void VerifyContactPropertyMetadata()
        {
            RunOnUIThread.Execute(() =>
            {
                Microsoft.UI.Xaml.XamlTypeInfo.XamlControlsXamlMetaDataProvider provider = new Microsoft.UI.Xaml.XamlTypeInfo.XamlControlsXamlMetaDataProvider();
                var picturePersonType = provider.GetXamlType(typeof(PersonPicture).FullName);
                var contactMember = picturePersonType.GetMember("Contact");
                var memberType = contactMember.Type;
                Verify.AreEqual(memberType.BaseType.FullName, "Object");
            });
        }

        [TestMethod]
        public void VerifySmallWidthAndHeightDoNotCrash()
        {
            ManualResetEvent sizeChangedEvent = new ManualResetEvent(false);
            RunOnUIThread.Execute(() =>
            {
                var personPicture = new PersonPicture();
                Content = personPicture;
                Content.UpdateLayout();
                personPicture.SizeChanged += (sender, args) => sizeChangedEvent.Set();
                personPicture.Width = 0.4;
                personPicture.Height = 0.4;
                Content.UpdateLayout();
            });
            sizeChangedEvent.WaitOne();
        }

        [TestMethod]
        public void VerifyVSMStatesForPhotosAndInitials()
        {
            RunOnUIThread.Execute(() =>
            {
                var personPicture = new PersonPicture();
                Content = personPicture;
                Content.UpdateLayout();
                var initialsTextBlock = (TextBlock)VisualTreeUtils.FindVisualChildByName(personPicture, "InitialsTextBlock");
                personPicture.IsGroup = true;
                Content.UpdateLayout();
                Verify.AreEqual(initialsTextBlock.FontFamily.Source, "Segoe Fluent Icons,Segoe MDL2 Assets");
                Verify.AreEqual(initialsTextBlock.Text, "\xE716");

                personPicture.IsGroup = false;
                personPicture.Initials = "JS";
                Content.UpdateLayout();
                Verify.AreEqual(initialsTextBlock.FontFamily.Source, "Segoe UI Variable");
                Verify.AreEqual(initialsTextBlock.Text, "JS");

                personPicture.Initials = "";
                Content.UpdateLayout();
                Verify.AreEqual(initialsTextBlock.FontFamily.Source, "Segoe Fluent Icons,Segoe MDL2 Assets");
                Verify.AreEqual(initialsTextBlock.Text, "\xE77B");

                // Make sure that custom FontFamily takes effect after the control is created
                // and also goes back to the MDL2 font after setting IsGroup = true.
                personPicture.FontFamily = new FontFamily("Segoe UI Emoji");
                personPicture.Initials = "👍";
                Content.UpdateLayout();
                Verify.AreEqual(initialsTextBlock.FontFamily.Source, "Segoe UI Emoji");
                Verify.AreEqual(initialsTextBlock.Text, "👍");

                personPicture.IsGroup = true;
                Content.UpdateLayout();
                Verify.AreEqual(initialsTextBlock.FontFamily.Source, "Segoe Fluent Icons,Segoe MDL2 Assets");
                Verify.AreEqual(initialsTextBlock.Text, "\xE716");
            });
        }

        [TestMethod]
        public void VerifyInitialsHiddenWhenProfilePictureSet()
        {
            try
            {
                RunOnUIThread.Execute(() =>
                {
                    var personPicture = new PersonPicture
                    {
                        Initials = "TT",
                        Opacity = 0.5,
                        ProfilePicture = new WriteableBitmap(16, 16)
                    };
                    Content = personPicture;
                    Content.UpdateLayout();

                    var initialsTextBlock = (TextBlock)VisualTreeUtils.FindVisualChildByName(personPicture, "InitialsTextBlock");
                    Verify.IsNotNull(initialsTextBlock, "Expected InitialsTextBlock template part.");
                    Verify.AreEqual(Visibility.Collapsed, initialsTextBlock.Visibility,
                        "InitialsTextBlock should be collapsed in Photo state so initials do not show behind the photo.");

                    personPicture.ProfilePicture = null;
                    Content.UpdateLayout();
                    Verify.AreEqual(Visibility.Visible, initialsTextBlock.Visibility,
                        "InitialsTextBlock should be visible after clearing ProfilePicture.");
                    Verify.AreEqual("TT", initialsTextBlock.Text);

                    personPicture.ProfilePicture = new WriteableBitmap(16, 16);
                    Content.UpdateLayout();
                    Verify.AreEqual(Visibility.Collapsed, initialsTextBlock.Visibility,
                        "InitialsTextBlock should collapse again when ProfilePicture is re-applied.");

                    personPicture.IsGroup = true;
                    Content.UpdateLayout();
                    Verify.AreEqual(Visibility.Visible, initialsTextBlock.Visibility,
                        "InitialsTextBlock should be visible in Group state.");
                    Verify.AreEqual("\xE716", initialsTextBlock.Text);
                });
            }
            finally
            {
                RunOnUIThread.Execute(() => Content = null);
            }
        }

        [TestMethod]
        public void VerifyInitialsStayVisibleForSourceWithoutLoadState()
        {
            try
            {
                RunOnUIThread.Execute(() =>
                {
                    var personPicture = new PersonPicture
                    {
                        Initials = "TT",
                        ProfilePicture = new RenderTargetBitmap()
                    };
                    Content = personPicture;
                    Content.UpdateLayout();

                    var initialsTextBlock = (TextBlock)VisualTreeUtils.FindVisualChildByName(personPicture, "InitialsTextBlock");
                    Verify.IsNotNull(initialsTextBlock, "Expected InitialsTextBlock template part.");
                    Verify.AreEqual(Visibility.Visible, initialsTextBlock?.Visibility,
                        "InitialsTextBlock should stay visible, because a RenderTargetBitmap does not report whether it has an image.");
                });
            }
            finally
            {
                RunOnUIThread.Execute(() => Content = null);
            }
        }

        [TestMethod]
        public void VerifyInitialsVisibilityForAsyncAndFailedProfilePicture()
        {
            var validOpened = new ManualResetEvent(false);
            var invalidFailed = new ManualResetEvent(false);
            PersonPicture personPicture = null;
            TextBlock initialsTextBlock = null;

            try
            {
                RunOnUIThread.Execute(() =>
                {
                    var invalidBitmap = new BitmapImage();
                    invalidBitmap.ImageFailed += (_, _) => invalidFailed.Set();
                    invalidBitmap.UriSource = new Uri("ms-appx:///Assets/NonExistentPersonPicture.png");

                    personPicture = new PersonPicture
                    {
                        Initials = "TT",
                        Opacity = 0.5,
                        ProfilePicture = invalidBitmap
                    };
                    Content = personPicture;
                    Content.UpdateLayout();

                    initialsTextBlock = (TextBlock)VisualTreeUtils.FindVisualChildByName(personPicture, "InitialsTextBlock");
                    Verify.IsNotNull(initialsTextBlock, "Expected InitialsTextBlock template part.");
                    Verify.AreEqual(Visibility.Visible, initialsTextBlock.Visibility,
                        "InitialsTextBlock should stay visible while an unloaded ProfilePicture URI is pending.");
                });

                Verify.IsTrue(invalidFailed.WaitOne(TimeSpan.FromSeconds(10)), "Invalid ProfilePicture URI should raise ImageFailed.");

                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(Visibility.Visible, initialsTextBlock.Visibility,
                        "InitialsTextBlock should remain visible when ProfilePicture fails to load.");
                    Verify.AreEqual("TT", initialsTextBlock.Text);

                    var validBitmap = new BitmapImage { DecodePixelWidth = 32 };
                    validBitmap.ImageOpened += (_, _) => validOpened.Set();
                    validBitmap.UriSource = GetTestAssetUri("rating_set.png");
                    personPicture.ProfilePicture = validBitmap;
                    Content.UpdateLayout();
                });

                Verify.IsTrue(validOpened.WaitOne(TimeSpan.FromSeconds(10)), "Valid ProfilePicture URI should raise ImageOpened.");

                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(Visibility.Collapsed, initialsTextBlock.Visibility,
                        "InitialsTextBlock should collapse once the ProfilePicture URI opens.");

                    invalidFailed.Reset();
                    var secondInvalidBitmap = new BitmapImage();
                    secondInvalidBitmap.ImageFailed += (_, _) => invalidFailed.Set();
                    secondInvalidBitmap.UriSource = new Uri("ms-appx:///Assets/NonExistentPersonPicture2.png");
                    personPicture.ProfilePicture = secondInvalidBitmap;
                    Content.UpdateLayout();

                    Verify.AreEqual(Visibility.Visible, initialsTextBlock.Visibility,
                        "InitialsTextBlock should immediately restore when switching from a loaded photo to an unloaded URI.");
                });

                Verify.IsTrue(invalidFailed.WaitOne(TimeSpan.FromSeconds(10)), "Second invalid ProfilePicture URI should raise ImageFailed.");

                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(Visibility.Visible, initialsTextBlock.Visibility,
                        "InitialsTextBlock should remain visible after switching to a failed ProfilePicture URI.");
                    Verify.AreEqual("TT", initialsTextBlock.Text);

                    // Updating text properties after ImageFailed must not misclassify the failed source as loaded.
                    personPicture.Initials = "AB";
                    Content.UpdateLayout();
                    Verify.AreEqual(Visibility.Visible, initialsTextBlock.Visibility,
                        "InitialsTextBlock should remain visible when Initials changes after ProfilePicture fails.");
                    Verify.AreEqual("AB", initialsTextBlock.Text);
                });

                // Verify a custom template that keeps InitialsTextBlock collapsed is not forced visible.
                RunOnUIThread.Execute(() =>
                {
                    var customTemplate = (ControlTemplate)Microsoft.UI.Xaml.Markup.XamlReader.Load(
                        @"<ControlTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
                                           xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'
                                           TargetType='PersonPicture'>
                            <Grid>
                              <TextBlock x:Name='InitialsTextBlock' Visibility='Collapsed' Text='CT' />
                            </Grid>
                          </ControlTemplate>");
                    var customPersonPicture = new PersonPicture
                    {
                        Initials = "CT",
                        Template = customTemplate
                    };
                    Content = customPersonPicture;
                    Content.UpdateLayout();
                    var customInitials = (TextBlock)VisualTreeUtils.FindVisualChildByName(customPersonPicture, "InitialsTextBlock");
                    Verify.IsNotNull(customInitials);
                    Verify.AreEqual(Visibility.Collapsed, customInitials.Visibility,
                        "Custom template keeping InitialsTextBlock collapsed must not be forced visible.");
                });

                // Verify an earlier ImageOpened handler releasing the PersonPicture mid-dispatch does not crash.
                using (var detachedOpened = new AutoResetEvent(false))
                {
                    BitmapImage sharedBitmap = null;
                    RoutedEventHandler onDetachedOpened = null;
                    try
                    {
                        RunOnUIThread.Execute(() =>
                        {
                            sharedBitmap = new BitmapImage { DecodePixelWidth = 32 };
                            onDetachedOpened = (_, _) =>
                            {
                                Content = null;
                                GC.Collect();
                                GC.WaitForPendingFinalizers();
                                GC.Collect();
                                detachedOpened.Set();
                            };
                            sharedBitmap.ImageOpened += onDetachedOpened;
                            var transient = new PersonPicture
                            {
                                Initials = "DR",
                                ProfilePicture = sharedBitmap
                            };
                            Content = transient;
                            Content.UpdateLayout();
                            sharedBitmap.UriSource = GetTestAssetUri("rating_set.png");
                        });
                        Verify.IsTrue(detachedOpened.WaitOne(TimeSpan.FromSeconds(10)), "Shared BitmapImage should complete dispatch cleanly after earlier handler releases PersonPicture.");
                    }
                    finally
                    {
                        RunOnUIThread.Execute(() =>
                        {
                            if (sharedBitmap != null && onDetachedOpened != null)
                            {
                                sharedBitmap.ImageOpened -= onDetachedOpened;
                            }
                        });
                    }
                }
            }
            finally
            {
                RunOnUIThread.Execute(() => Content = null);
            }
        }

        // Scenario: UriSource of the shown bitmap becomes null, as with an x:Bind in a recycled list item for a contact without a picture.
        // Expected: the initials are back at once. They are hidden again when the same bitmap is loaded again.
        [TestMethod]
        public void VerifyInitialsReturnWhenUriSourceIsCleared()
        {
            var uri = GetTestAssetUri("rating_set.png");

            Log.Comment("Bitmap with a URI");
            VerifyInitialsReturnWhenBitmapIsCleared(bitmap => bitmap.UriSource = uri);

            Log.Comment("Bitmap with a stream that is set right after its URI was cleared");
            // UriSource is null then, but setting it to null clears the image as well.
            // SetSourceAsync has to get the end of the read on the UI thread. A MemoryStream ends at once, a FileStream may end on another thread.
            var bytes = File.ReadAllBytes(uri.LocalPath);
            VerifyInitialsReturnWhenBitmapIsCleared(bitmap =>
            {
                bitmap.UriSource = uri;
                bitmap.UriSource = null;
                _ = bitmap.SetSourceAsync(new MemoryStream(bytes).AsRandomAccessStream());
            });
        }

        private void VerifyInitialsReturnWhenBitmapIsCleared(Action<BitmapImage> load)
        {
            var imageOpened = new AutoResetEvent(false);
            BitmapImage bitmap = null;
            PersonPicture personPicture = null;
            TextBlock initialsTextBlock = null;
            try
            {
                RunOnUIThread.Execute(() =>
                {
                    bitmap = new BitmapImage { DecodePixelWidth = 32 };
                    bitmap.ImageOpened += (_, _) => imageOpened.Set();
                    initialsTextBlock = ShowPersonPicture(bitmap, out personPicture);
                    load(bitmap);
                });
                Verify.IsTrue(imageOpened.WaitOne(TimeSpan.FromSeconds(10)), "The image should load.");

                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(Visibility.Collapsed, initialsTextBlock.Visibility, "The initials should be hidden once the image is loaded.");

                    bitmap.UriSource = null;
                    Verify.AreEqual(Visibility.Visible, initialsTextBlock.Visibility, "The initials should be back once the image is cleared.");

                    personPicture.Initials = "AB";
                    Verify.AreEqual(Visibility.Visible, initialsTextBlock.Visibility, "A change of the initials should not hide them.");

                    load(bitmap);
                });
                Verify.IsTrue(imageOpened.WaitOne(TimeSpan.FromSeconds(10)), "The image should load again.");

                RunOnUIThread.Execute(() => Verify.AreEqual(Visibility.Collapsed, initialsTextBlock.Visibility, "The initials should be hidden once the image is loaded again."));
            }
            finally
            {
                RunOnUIThread.Execute(() => Content = null);
            }
        }

        // Scenario: the app clears the image in its own handler of the opened event, which runs before the one of the PersonPicture.
        // Expected: the initials stay, because the image is gone.
        [TestMethod]
        public void VerifyInitialsStayVisibleWhenImageIsClearedWhileItOpens()
        {
            var imageOpened = new AutoResetEvent(false);
            TextBlock initialsTextBlock = null;
            try
            {
                RunOnUIThread.Execute(() =>
                {
                    var bitmap = new BitmapImage { DecodePixelWidth = 32 };
                    bitmap.ImageOpened += (_, _) =>
                    {
                        bitmap.UriSource = null;
                        imageOpened.Set();
                    };
                    initialsTextBlock = ShowPersonPicture(bitmap, out _);
                    bitmap.UriSource = GetTestAssetUri("rating_set.png");
                });
                Verify.IsTrue(imageOpened.WaitOne(TimeSpan.FromSeconds(10)), "The image should load.");

                RunOnUIThread.Execute(() => Verify.AreEqual(Visibility.Visible, initialsTextBlock.Visibility, "The initials should stay when the image is gone."));
            }
            finally
            {
                RunOnUIThread.Execute(() => Content = null);
            }
        }

        // Scenario: an SVG is loaded.
        // Expected: the initials stay behind it. It does not report whether it has an image, and it raises Opened only for its first one, so
        // hiding them could leave the PersonPicture empty.
        [TestMethod]
        public void VerifyInitialsStayVisibleForSvg()
        {
            var imageOpened = new AutoResetEvent(false);
            TextBlock initialsTextBlock = null;
            try
            {
                RunOnUIThread.Execute(() =>
                {
                    var svg = new SvgImageSource();
                    svg.Opened += (_, _) => imageOpened.Set();
                    initialsTextBlock = ShowPersonPicture(svg, out _);
                    svg.UriSource = GetTestAssetUri("libre-camera-panorama.svg");
                });
                Verify.IsTrue(imageOpened.WaitOne(TimeSpan.FromSeconds(10)), "The SVG should load.");

                RunOnUIThread.Execute(() => Verify.AreEqual(Visibility.Visible, initialsTextBlock.Visibility, "The initials should stay behind an SVG."));
            }
            finally
            {
                RunOnUIThread.Execute(() => Content = null);
            }
        }

        // Scenario: a loaded badge changes between a glyph, a number and an image.
        // Expected: only the image, else the non-zero number, else the glyph is drawn. The parts share one spot, so the others are empty.
        [TestMethod]
        public void VerifyBadgeShowsOnlyOneContentAfterChanges()
        {
            try
            {
                RunOnUIThread.Execute(() =>
                {
                    var personPicture = new PersonPicture { BadgeGlyph = "\uE765" };
                    Content = personPicture;
                    Content.UpdateLayout();

                    var badgeGrid = (FrameworkElement)VisualTreeUtils.FindVisualChildByName(personPicture, "BadgeGrid");
                    var numberText = (TextBlock)VisualTreeUtils.FindVisualChildByName(personPicture, "BadgeNumberTextBlock");
                    var glyphIcon = (FontIcon)VisualTreeUtils.FindVisualChildByName(personPicture, "BadgeGlyphIcon");
                    var badgingEllipse = (Microsoft.UI.Xaml.Shapes.Ellipse)VisualTreeUtils.FindVisualChildByName(personPicture, "BadgingEllipse");

                    void VerifyBadge(string number, string glyph, bool image, string step)
                    {
                        Content.UpdateLayout();
                        bool visible = image || number != "" || glyph != "";
                        Verify.AreEqual(visible ? Visibility.Visible : Visibility.Collapsed, badgeGrid.Visibility, step + ": badge visibility");
                        Verify.AreEqual(number, numberText.Text, step + ": number");
                        Verify.AreEqual(glyph, glyphIcon.Glyph, step + ": glyph");
                        Verify.AreEqual(image, badgingEllipse.Fill is ImageBrush, step + ": image");
                    }

                    VerifyBadge("", "\uE765", false, "Glyph only");
                    personPicture.BadgeNumber = 2;
                    VerifyBadge("2", "", false, "Number set over the glyph");
                    personPicture.BadgeNumber = 0;
                    VerifyBadge("", "\uE765", false, "Number reset to 0");

                    personPicture.BadgeGlyph = "";
                    VerifyBadge("", "", false, "Glyph cleared");
                    personPicture.BadgeNumber = 3;
                    VerifyBadge("3", "", false, "Number only");
                    personPicture.BadgeGlyph = "\uE765";
                    VerifyBadge("3", "", false, "Glyph set under the number");

                    personPicture.BadgeImageSource = new WriteableBitmap(16, 16);
                    VerifyBadge("", "", true, "Image set over the number");
                    personPicture.BadgeImageSource = null;
                    VerifyBadge("3", "", false, "Image cleared, number back");

                    personPicture.BadgeNumber = 0;
                    VerifyBadge("", "\uE765", false, "Number cleared, glyph back");
                    personPicture.BadgeImageSource = new WriteableBitmap(16, 16);
                    VerifyBadge("", "", true, "Image set over the glyph");
                    personPicture.BadgeImageSource = null;
                    VerifyBadge("", "\uE765", false, "Image cleared, glyph back");

                    personPicture.BadgeGlyph = "";
                    VerifyBadge("", "", false, "No badge");
                });
            }
            finally
            {
                RunOnUIThread.Execute(() => Content = null);
            }
        }

        private TextBlock ShowPersonPicture(ImageSource profilePicture, out PersonPicture personPicture)
        {
            personPicture = new PersonPicture { Initials = "TT", ProfilePicture = profilePicture };
            Content = personPicture;
            Content.UpdateLayout();
            return (TextBlock)VisualTreeUtils.FindVisualChildByName(personPicture, "InitialsTextBlock");
        }

        // The assets are next to the test assembly. The test process itself can run from another folder.
        private static Uri GetTestAssetUri(string fileName)
        {
            string path = Path.Combine(Path.GetDirectoryName(Assembly.GetExecutingAssembly().Location), "Assets", fileName);
            Verify.IsTrue(File.Exists(path), $"Expected test asset at {path}.");
            return new Uri(path);
        }

        [TestMethod]
        [TestProperty("TestPass:MaxOSVer", "22621")] // This test is currently failing on 23h2, hence stop at 22h2 which is 22621.
        public void VerifyPersonPictureVisualTree()
        {
            PersonPicture personPicture = null;
            RunOnUIThread.Execute(() =>
            {
                personPicture = new PersonPicture { Initials="LC", Width=100, Height=100 };
            });
            TestUtilities.SetAsVisualTreeRoot(personPicture);

            VisualTreeTestHelper.VerifyVisualTree(root: personPicture, verificationFileNamePrefix: "PersonPicture");
        }
    }
}
