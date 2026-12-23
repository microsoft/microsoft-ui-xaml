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

                // Verify SvgImageSource Opened collapses initials and OpenFailed keeps initials visible.
                using (var svgOpened = new AutoResetEvent(false))
                using (var svgFailed = new AutoResetEvent(false))
                {
                    PersonPicture svgPersonPicture = null;
                    TextBlock svgInitials = null;
                    SvgImageSource validSvg = null;
                    SvgImageSource invalidSvg = null;
                    global::Windows.Foundation.TypedEventHandler<SvgImageSource, SvgImageSourceOpenedEventArgs> onSvgOpened = null;
                    global::Windows.Foundation.TypedEventHandler<SvgImageSource, SvgImageSourceFailedEventArgs> onSvgFailed = null;
                    try
                    {
                        RunOnUIThread.Execute(() =>
                        {
                            validSvg = new SvgImageSource();
                            onSvgOpened = (_, _) => svgOpened.Set();
                            validSvg.Opened += onSvgOpened;
                            validSvg.UriSource = GetTestAssetUri("libre-camera-panorama.svg");
                            svgPersonPicture = new PersonPicture
                            {
                                Initials = "SV",
                                ProfilePicture = validSvg
                            };
                            Content = svgPersonPicture;
                            Content.UpdateLayout();
                            svgInitials = (TextBlock)VisualTreeUtils.FindVisualChildByName(svgPersonPicture, "InitialsTextBlock");
                            Verify.IsNotNull(svgInitials);
                            Verify.AreEqual(Visibility.Visible, svgInitials.Visibility, "Initials should stay visible while SvgImageSource is pending.");
                        });
                        Verify.IsTrue(svgOpened.WaitOne(TimeSpan.FromSeconds(10)), "Valid SvgImageSource should raise Opened.");

                        RunOnUIThread.Execute(() =>
                        {
                            Verify.AreEqual(Visibility.Collapsed, svgInitials.Visibility, "Initials should collapse once SvgImageSource raises Opened.");
                            invalidSvg = new SvgImageSource();
                            onSvgFailed = (_, _) => svgFailed.Set();
                            invalidSvg.OpenFailed += onSvgFailed;
                            invalidSvg.UriSource = new Uri("ms-appx:///Assets/NonExistentPersonPicture.svg");
                            svgPersonPicture.ProfilePicture = invalidSvg;
                            Content.UpdateLayout();
                            Verify.AreEqual(Visibility.Visible, svgInitials.Visibility, "Initials should restore immediately when switching to an unloaded SvgImageSource.");
                        });
                        Verify.IsTrue(svgFailed.WaitOne(TimeSpan.FromSeconds(10)), "Invalid SvgImageSource should raise OpenFailed.");

                        RunOnUIThread.Execute(() =>
                        {
                            Verify.AreEqual(Visibility.Visible, svgInitials.Visibility, "Initials should remain visible after SvgImageSource OpenFailed.");
                        });
                    }
                    finally
                    {
                        RunOnUIThread.Execute(() =>
                        {
                            if (validSvg != null && onSvgOpened != null)
                            {
                                validSvg.Opened -= onSvgOpened;
                            }
                            if (invalidSvg != null && onSvgFailed != null)
                            {
                                invalidSvg.OpenFailed -= onSvgFailed;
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

        // Scenario: UriSource of the shown image becomes null, as with an x:Bind in a recycled list item for a contact without a picture.
        // Expected: the initials are back at once. They are hidden again when the same bitmap is loaded again.
        [TestMethod]
        public void VerifyInitialsReturnWhenUriSourceIsCleared()
        {
            var imageOpened = new AutoResetEvent(false);
            var bitmapUri = GetTestAssetUri("rating_set.png");
            var svgUri = GetTestAssetUri("libre-camera-panorama.svg");
            BitmapImage bitmap = null;
            SvgImageSource svg = null;
            RunOnUIThread.Execute(() =>
            {
                bitmap = new BitmapImage { DecodePixelWidth = 32 };
                bitmap.ImageOpened += (_, _) => imageOpened.Set();
                svg = new SvgImageSource();
                svg.Opened += (_, _) => imageOpened.Set();
            });

            Log.Comment("Bitmap with a URI");
            VerifyInitialsReturnWhenImageIsCleared(bitmap, imageOpened, load: () => bitmap.UriSource = bitmapUri, clear: () => bitmap.UriSource = null);

            Log.Comment("Bitmap from a stream. UriSource is null then, but setting it to null clears the image as well.");
            // SetSourceAsync has to get the end of the read on the UI thread. A MemoryStream ends at once, a FileStream may end on another thread.
            var bitmapBytes = File.ReadAllBytes(bitmapUri.LocalPath);
            VerifyInitialsReturnWhenImageIsCleared(bitmap, imageOpened,
                load: () => _ = bitmap.SetSourceAsync(new MemoryStream(bitmapBytes).AsRandomAccessStream()),
                clear: () => bitmap.UriSource = null);

            Log.Comment("SVG");
            VerifyInitialsReturnWhenImageIsCleared(svg, imageOpened, load: () => svg.UriSource = svgUri, clear: () => svg.UriSource = null);
        }

        private void VerifyInitialsReturnWhenImageIsCleared(ImageSource image, AutoResetEvent imageOpened, Action load, Action clear)
        {
            PersonPicture personPicture = null;
            TextBlock initialsTextBlock = null;
            try
            {
                RunOnUIThread.Execute(() =>
                {
                    initialsTextBlock = ShowPersonPicture(image, out personPicture);
                    load();
                });
                Verify.IsTrue(imageOpened.WaitOne(TimeSpan.FromSeconds(10)), "The image should load.");

                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(Visibility.Collapsed, initialsTextBlock.Visibility, "The initials should be hidden once the image is loaded.");

                    clear();
                    Verify.AreEqual(Visibility.Visible, initialsTextBlock.Visibility, "The initials should be back once the image is cleared.");

                    personPicture.Initials = "AB";
                    Verify.AreEqual(Visibility.Visible, initialsTextBlock.Visibility, "A change of the initials should not hide them.");
                });

                // An SVG raises Opened only for its first image.
                if (image is BitmapImage)
                {
                    RunOnUIThread.Execute(load);
                    Verify.IsTrue(imageOpened.WaitOne(TimeSpan.FromSeconds(10)), "The image should load again.");

                    RunOnUIThread.Execute(() =>
                    {
                        Verify.AreEqual(Visibility.Collapsed, initialsTextBlock.Visibility, "The initials should be hidden once the image is loaded again.");
                        clear();
                    });
                }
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
            var bitmapUri = GetTestAssetUri("rating_set.png");
            var svgUri = GetTestAssetUri("libre-camera-panorama.svg");
            var svgBytes = File.ReadAllBytes(svgUri.LocalPath);
            foreach (string image in new[] { "bitmap", "SVG", "SVG from a stream" })
            {
                var imageOpened = new AutoResetEvent(false);
                TextBlock initialsTextBlock = null;
                try
                {
                    RunOnUIThread.Execute(() =>
                    {
                        if (image == "bitmap")
                        {
                            var bitmap = new BitmapImage { DecodePixelWidth = 32 };
                            bitmap.ImageOpened += (_, _) =>
                            {
                                bitmap.UriSource = null;
                                imageOpened.Set();
                            };
                            initialsTextBlock = ShowPersonPicture(bitmap, out _);
                            bitmap.UriSource = bitmapUri;
                            return;
                        }

                        var svg = new SvgImageSource();
                        svg.Opened += (_, _) =>
                        {
                            svg.UriSource = null;
                            imageOpened.Set();
                        };
                        initialsTextBlock = ShowPersonPicture(svg, out _);
                        if (image == "SVG")
                        {
                            svg.UriSource = svgUri;
                        }
                        else
                        {
                            _ = svg.SetSourceAsync(new MemoryStream(svgBytes).AsRandomAccessStream());
                        }
                    });
                    Verify.IsTrue(imageOpened.WaitOne(TimeSpan.FromSeconds(10)), $"The {image} should load.");

                    RunOnUIThread.Execute(() => Verify.AreEqual(Visibility.Visible, initialsTextBlock.Visibility, $"The initials should stay when the {image} is gone."));
                }
                finally
                {
                    RunOnUIThread.Execute(() => Content = null);
                }
            }
        }

        // Scenario: an SVG is cleared before it has loaded. Then it is loaded from a stream, which does not change UriSource.
        // Expected: the initials are hidden, because the event is for the new image.
        [TestMethod]
        public void VerifyInitialsAreHiddenForSvgFromStreamAfterUriWasCleared()
        {
            var imageOpened = new AutoResetEvent(false);
            var svgUri = GetTestAssetUri("libre-camera-panorama.svg");
            var svgBytes = File.ReadAllBytes(svgUri.LocalPath);
            SvgImageSource svg = null;
            TextBlock initialsTextBlock = null;
            try
            {
                RunOnUIThread.Execute(() =>
                {
                    svg = new SvgImageSource();
                    svg.Opened += (_, _) => imageOpened.Set();
                    initialsTextBlock = ShowPersonPicture(svg, out _);
                    svg.UriSource = svgUri;
                    svg.UriSource = null;
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() => _ = svg.SetSourceAsync(new MemoryStream(svgBytes).AsRandomAccessStream()));
                Verify.IsTrue(imageOpened.WaitOne(TimeSpan.FromSeconds(10)), "The SVG should load.");

                RunOnUIThread.Execute(() => Verify.AreEqual(Visibility.Collapsed, initialsTextBlock.Visibility, "The initials should be hidden once the SVG is loaded."));
            }
            finally
            {
                RunOnUIThread.Execute(() => Content = null);
            }
        }

        // Scenario: a bitmap that showed a picture gets a source that cannot be loaded. Then it is set again, as in a recycled list item.
        // Expected: the initials are visible. The bitmap does not report the size of its earlier picture, which would make it look loaded.
        [TestMethod]
        public void VerifyInitialsStayVisibleForBitmapThatFailedToLoadAgain()
        {
            var imageOpened = new AutoResetEvent(false);
            var imageFailed = new AutoResetEvent(false);
            var uri = GetTestAssetUri("rating_set.png");
            BitmapImage bitmap = null;
            try
            {
                RunOnUIThread.Execute(() =>
                {
                    bitmap = new BitmapImage();
                    bitmap.ImageOpened += (_, _) => imageOpened.Set();
                    bitmap.ImageFailed += (_, _) => imageFailed.Set();
                    ShowPersonPicture(bitmap, out _);
                    bitmap.UriSource = uri;
                });
                Verify.IsTrue(imageOpened.WaitOne(TimeSpan.FromSeconds(10)), "The image should load.");

                RunOnUIThread.Execute(() =>
                {
                    Verify.IsGreaterThan(bitmap.PixelWidth, 0);
                    bitmap.UriSource = new Uri(uri.LocalPath + ".missing");
                });
                Verify.IsTrue(imageFailed.WaitOne(TimeSpan.FromSeconds(10)), "The missing image should fail.");

                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(0, bitmap.PixelWidth, "A bitmap that could not be loaded has no width.");
                    Verify.AreEqual(0, bitmap.PixelHeight, "A bitmap that could not be loaded has no height.");

                    var initialsTextBlock = ShowPersonPicture(bitmap, out _);
                    Verify.AreEqual(Visibility.Visible, initialsTextBlock.Visibility, "The initials should be visible for a bitmap without a picture.");
                });
            }
            finally
            {
                RunOnUIThread.Execute(() => Content = null);
            }
        }

        // Scenario: an SVG that is loaded already is set again.
        // Expected: the initials stay behind it. It raises Opened only for its first image and does not report that it is loaded, so
        // hiding them could leave the PersonPicture empty.
        [TestMethod]
        public void VerifyInitialsStayVisibleForSvgThatIsLoadedAlready()
        {
            var imageOpened = new AutoResetEvent(false);
            var uri = GetTestAssetUri("libre-camera-panorama.svg");
            PersonPicture personPicture = null;
            TextBlock initialsTextBlock = null;
            SvgImageSource svg = null;
            try
            {
                RunOnUIThread.Execute(() =>
                {
                    svg = new SvgImageSource();
                    svg.Opened += (_, _) => imageOpened.Set();
                    initialsTextBlock = ShowPersonPicture(svg, out personPicture);
                    svg.UriSource = uri;
                });
                Verify.IsTrue(imageOpened.WaitOne(TimeSpan.FromSeconds(10)), "The SVG should load.");

                RunOnUIThread.Execute(() =>
                {
                    personPicture.ProfilePicture = null;
                    personPicture.ProfilePicture = svg;
                    Content.UpdateLayout();
                });
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() => Verify.AreEqual(Visibility.Visible, initialsTextBlock.Visibility, "The initials should stay behind an SVG that was loaded before."));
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
