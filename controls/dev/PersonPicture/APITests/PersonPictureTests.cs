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

                    var validAssetPath = Path.GetFullPath(Path.Combine(AppContext.BaseDirectory, "Assets", "rating_set.png"));
                    Verify.IsTrue(File.Exists(validAssetPath), $"Expected test asset at {validAssetPath}.");
                    var validBitmap = new BitmapImage { DecodePixelWidth = 32 };
                    validBitmap.ImageOpened += (_, _) => validOpened.Set();
                    validBitmap.UriSource = new Uri(validAssetPath);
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
                            var validAssetPath = Path.GetFullPath(Path.Combine(AppContext.BaseDirectory, "Assets", "rating_set.png"));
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
                            sharedBitmap.UriSource = new Uri(validAssetPath);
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
                            var validSvgPath = Path.GetFullPath(Path.Combine(AppContext.BaseDirectory, "Assets", "libre-camera-panorama.svg"));
                            Verify.IsTrue(File.Exists(validSvgPath), $"Expected SVG test asset at {validSvgPath}.");
                            validSvg = new SvgImageSource();
                            onSvgOpened = (_, _) => svgOpened.Set();
                            validSvg.Opened += onSvgOpened;
                            validSvg.UriSource = new Uri(validSvgPath);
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
