// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using System.Collections.Generic;
using System.Globalization;
using System.Linq;
using System.Runtime.InteropServices.WindowsRuntime;
using System.Threading;
using System.Threading.Tasks;
using Windows.ApplicationModel.Contacts;
using Windows.Foundation;
using Windows.Graphics.Imaging;
using Windows.Storage.Streams;

using MUXControlsTestApp.Utilities;

using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Markup;
using Microsoft.UI.Xaml.Media;
using Microsoft.UI.Xaml.Media.Imaging;
using Microsoft.UI.Xaml.Shapes;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    // PersonPicture behaviors that need no real input: how display names and contact names in different scripts
    // become initials (PersonPicture.TemplateSettings.ActualInitials, shown by the InitialsTextBlock template part),
    // the badge parts of a loaded control, the automation peer class name, automation names that the app gives, contact
    // thumbnails (including picture loads that are cancelled or fail) and size changes.
    [TestClass]
    public class PersonPictureCoverageTests : ApiTestBase
    {
        private const string PersonGlyph = "\uE77B";
        private static readonly TimeSpan LoadTimeout = TimeSpan.FromSeconds(10);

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

        // Script blocks whose letters make a name "glyph" or "symbolic": such names get no initials.
        // Each entry lists the first and last code point of the block (U+FEFF is excluded because it ends the
        // name scan) and one letter inside it.
        private static readonly int[][] NoInitialsBlocks = new int[][]
        {
            new[] { 0x0250, 0x02AF, 0x0259 }, // IPA Extensions
            new[] { 0x0600, 0x06FF, 0x0627 }, // Arabic
            new[] { 0x0750, 0x077F, 0x0760 }, // Arabic Supplement
            new[] { 0x08A0, 0x08FF, 0x08B0 }, // Arabic Extended-A
            new[] { 0xFB50, 0xFDFF, 0xFB56 }, // Arabic Presentation Forms-A
            new[] { 0xFE70, 0xFEFE, 0xFE8D }, // Arabic Presentation Forms-B
            new[] { 0x0900, 0x097F, 0x0905 }, // Devanagari
            new[] { 0xA8E0, 0xA8FF, 0xA8F2 }, // Devanagari Extended
            new[] { 0x0980, 0x09FF, 0x0985 }, // Bangla
            new[] { 0x0A00, 0x0A7F, 0x0A05 }, // Gurmukhi
            new[] { 0x0A80, 0x0AFF, 0x0A85 }, // Gujarati
            new[] { 0x0B00, 0x0B7F, 0x0B05 }, // Odia
            new[] { 0x0B80, 0x0BFF, 0x0B85 }, // Tamil
            new[] { 0x0C00, 0x0C7F, 0x0C05 }, // Telugu
            new[] { 0x0C80, 0x0CFF, 0x0C85 }, // Kannada
            new[] { 0x0D00, 0x0D7F, 0x0D05 }, // Malayalam
            new[] { 0x0D80, 0x0DFF, 0x0D85 }, // Sinhala
            new[] { 0x0E00, 0x0E7F, 0x0E01 }, // Thai
            new[] { 0x0E80, 0x0EFF, 0x0E81 }, // Lao
            new[] { 0x4E00, 0x9FFF, 0x674E }, // CJK Unified Ideographs
            new[] { 0x3400, 0x4DBF, 0x3500 }, // CJK Unified Ideographs Extension A
            new[] { 0x2E80, 0x2EFF, 0x2E81 }, // CJK Radicals Supplement
            new[] { 0x3000, 0x303F, 0x3005 }, // CJK Symbols and Punctuation
            new[] { 0x31C0, 0x31EF, 0x31C1 }, // CJK Strokes
            new[] { 0x3200, 0x32FF, 0x3220 }, // Enclosed CJK Letters and Months
            new[] { 0x3300, 0x33FF, 0x3300 }, // CJK Compatibility
            new[] { 0xF900, 0xFAFF, 0xF91D }, // CJK Compatibility Ideographs
            new[] { 0xFE30, 0xFE4F, 0xFE35 }, // CJK Compatibility Forms
            new[] { 0x0370, 0x03FF, 0x0391 }, // Greek and Coptic
            new[] { 0x0590, 0x05FF, 0x05D0 }, // Hebrew
            new[] { 0x0530, 0x058F, 0x0531 }, // Armenian
        };

        // Latin and Cyrillic blocks (and combining diacritical marks) whose letters keep a name's initials:
        // first code point, last code point and one letter inside the block.
        private static readonly int[][] InitialsBlocks = new int[][]
        {
            new[] { 0x0080, 0x00FF, 0x00C9 }, // Latin-1 Supplement
            new[] { 0x0100, 0x017F, 0x0141 }, // Latin Extended-A
            new[] { 0x0180, 0x024F, 0x01B5 }, // Latin Extended-B
            new[] { 0x2C60, 0x2C7F, 0x2C62 }, // Latin Extended-C
            new[] { 0xA720, 0xA7FF, 0xA732 }, // Latin Extended-D
            new[] { 0xAB30, 0xAB6F, 0xAB50 }, // Latin Extended-E
            new[] { 0x1E00, 0x1EFF, 0x1E9E }, // Latin Extended Additional
            new[] { 0x0400, 0x04FF, 0x0416 }, // Cyrillic
            new[] { 0x0500, 0x052F, 0x0510 }, // Cyrillic Supplement
            new[] { 0x0300, 0x036F, 0x0301 }, // Combining Diacritical Marks
        };

        // Code points next to the blocks above that belong to none of them. They neither give nor block initials.
        private static readonly int[] NeutralCodePoints = new int[]
        {
            0x02B0, 0x0700, 0x074F, 0x0780, 0x089F, 0x0F00, 0x1DFF, 0x1F00, 0x2C5F, 0x2C80, 0x2DFF, 0x2F00, 0x3040,
            0x31BF, 0x31F0, 0x4DC0, 0xA000, 0xA71F, 0xA800, 0xA8DF, 0xA900, 0xAB2F, 0xAB70, 0xF8FF, 0xFB00, 0xFB4F,
            0xFE00, 0xFE50, 0xFE6F, 0xFF21,
        };

        [TestMethod]
        [TestProperty("Description", "A display name whose first characters include a letter of an Arabic, Indic, Thai, Lao, IPA, CJK, Greek, Hebrew or Armenian block gets no initials, even next to Latin letters, and shows the person glyph.")]
        public void CheckPersonPictureInitialsSuppressedForGlyphAndSymbolicScripts()
        {
            RunOnUI(() =>
            {
                foreach (var block in NoInitialsBlocks)
                {
                    foreach (var codePoint in block)
                    {
                        string c = ((char)codePoint).ToString();
                        VerifyInitials(c, "");
                        VerifyInitials(c + "a", "");
                        VerifyInitials("a" + c, "");
                    }
                }

                // Mixed Arabic and CJK letters give no initials in either order.
                VerifyInitials("\u0627\u674E", "");
                VerifyInitials("\u674E\u0627", "");

                var personPicture = new PersonPicture { DisplayName = "\u0627\u0628 Zed" };
                Content = personPicture;
                Content.UpdateLayout();
                var initialsTextBlock = Require<TextBlock>(VisualTreeUtils.FindVisualChildByName(personPicture, "InitialsTextBlock"), "InitialsTextBlock");
                Verify.AreEqual("", personPicture.TemplateSettings.ActualInitials, "ActualInitials of an Arabic display name");
                Verify.AreEqual(PersonGlyph, initialsTextBlock.Text, "A name without initials shows the person glyph");
                Verify.AreEqual("\u0627\u0628 Zed", AutomationProperties.GetName(personPicture), "The automation name is still the display name");
            });
        }

        [TestMethod]
        [TestProperty("Description", "A display name starting with a Latin-1, Latin Extended, Cyrillic or combining letter keeps that letter as its initial, ASCII letters are upper-cased, and characters of other blocks neither give nor block initials.")]
        public void CheckPersonPictureInitialsKeptForLatinCyrillicAndOtherScripts()
        {
            RunOnUI(() =>
            {
                foreach (var block in InitialsBlocks)
                {
                    foreach (var codePoint in block)
                    {
                        string c = ((char)codePoint).ToString();
                        VerifyInitialsIgnoringCase(c, c);
                        VerifyInitialsIgnoringCase(c + " Zed", c + "Z");
                    }
                }

                foreach (var codePoint in NeutralCodePoints)
                {
                    string c = ((char)codePoint).ToString();
                    VerifyInitials(c, "");
                    VerifyInitialsIgnoringCase(c + "a", c);
                }

                // A supplementary character (a surrogate pair) on its own gives no initials.
                VerifyInitials("\U00020000", "");

                // ASCII upper-casing does not depend on the C runtime locale, so it is compared exactly.
                VerifyInitials("zed quinn", "ZQ");

                var personPicture = new PersonPicture { DisplayName = "\u00C9lodie Zola" };
                Content = personPicture;
                Content.UpdateLayout();
                var initialsTextBlock = Require<TextBlock>(VisualTreeUtils.FindVisualChildByName(personPicture, "InitialsTextBlock"), "InitialsTextBlock");
                VerifyEqualIgnoringCase("\u00C9Z", personPicture.TemplateSettings.ActualInitials, "ActualInitials of a Latin-1 display name");
                Verify.AreEqual(personPicture.TemplateSettings.ActualInitials, initialsTextBlock.Text, "InitialsTextBlock shows ActualInitials");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Only the first three characters of a display name decide whether it gets initials; a glyph or symbolic letter among them wins over Latin letters, other characters are neutral and U+FEFF ends the scan.")]
        public void CheckPersonPictureInitialsFirstThreeCharacterPrecedence()
        {
            RunOnUI(() =>
            {
                VerifyInitials("ABC\u674E", "A");
                VerifyInitials("AB\u674E", "");
                VerifyInitials("\u674EAB", "");
                VerifyInitials("A\u0627B", "");
                VerifyInitials("\u3042a b", "\u3042B");
                VerifyInitials("\u3042\u3044\u3046", "");
                VerifyInitials("\u3042\u3044\u3046a", "");
                VerifyInitials("\uFEFFAb", "");
                VerifyInitials("A\uFEFF\u674E", "A");
                VerifyInitials("john ronald tolkien", "JT");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Initials skip leading ASCII punctuation of a word (but not digits, [ or `), fall back to the first character of an all-punctuation word, and keep the combining diacritical marks that follow the initial.")]
        public void CheckPersonPictureInitialsSkipLeadingPunctuationKeepDiacritics()
        {
            RunOnUI(() =>
            {
                VerifyInitials("!ann /bob", "AB");
                VerifyInitials("\"ann *bob", "AB");
                VerifyInitials(":ann @bob", "AB");
                VerifyInitials("<ann ?bob", "AB");
                VerifyInitials("{ann ~bob", "AB");
                VerifyInitials("|ann }bob", "AB");
                VerifyInitials("0ann 9bob", "09");
                VerifyInitials("[ann", "[");
                VerifyInitials("`ann", "`");
                VerifyInitials("--- smith", "-S");
                VerifyInitials("!!!", "!");
                // Mixed punctuation shows that the fallback is the word's FIRST character.
                VerifyInitials("!?#", "!");
                VerifyInitials("-?! smith", "-S");
                VerifyInitials("E\u0301mile zola", "E\u0301Z");
                VerifyInitials("A\u0300\u036Fb", "A\u0300\u036F");
                VerifyInitials("A\u02FFb", "A");
                VerifyInitials("A\u0301\u0301\u0370x", "A\u0301\u0301");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Initials come from the first and last of at most 25 space-separated tokens (empty tokens count), one trailing bracket group is removed, and a name with no words gets no initials.")]
        public void CheckPersonPictureInitialsWordSplitAndTrailingBrackets()
        {
            RunOnUI(() =>
            {
                VerifyInitials("   ", "");
                VerifyInitials("(OSG)", "");
                VerifyInitials("John Smith)", "JS");
                VerifyInitials("John Smith}", "JS");
                VerifyInitials("John Smith]", "JS");
                VerifyInitials("John {Smith}", "J");
                // Only the final bracket group is removed, not everything from the first opening bracket.
                VerifyInitials("John (Jr) Smith (OSG)", "JS");
                VerifyInitials("John [Smith)", "J[");

                VerifyInitials(Words(24), "AX");
                VerifyInitials(Words(25), "AY");
                VerifyInitials(Words(26), "AY");
                VerifyInitials("A" + new string(' ', 24) + "B", "AB");
                VerifyInitials("A" + new string(' ', 25) + "B", "A");

                var personPicture = new PersonPicture { DisplayName = "   " };
                Content = personPicture;
                Content.UpdateLayout();
                var initialsTextBlock = Require<TextBlock>(VisualTreeUtils.FindVisualChildByName(personPicture, "InitialsTextBlock"), "InitialsTextBlock");
                Verify.AreEqual(PersonGlyph, initialsTextBlock.Text, "A blank display name shows the person glyph");
                Verify.AreEqual("   ", AutomationProperties.GetName(personPicture), "The automation name is the display name as given");
            });
        }

        [TestMethod]
        [TestProperty("Description", "A Contact with first and last name gets initials from both only when the first name is Latin; otherwise its display name is used. DisplayName and Initials take precedence over the contact, and clearing them falls back to it.")]
        public void CheckPersonPictureContactNamesDriveInitials()
        {
            RunOnUI(() =>
            {
                var cjk = new Contact { FirstName = "\u674E", LastName = "\u738B" };
                var personPicture = new PersonPicture { Contact = cjk };
                Verify.IsFalse(string.IsNullOrEmpty(cjk.DisplayName), "Precondition: the CJK contact has a display name");
                Verify.AreEqual("", personPicture.TemplateSettings.ActualInitials, "A CJK first name gives no initials, even with a display name");
                Verify.AreEqual(cjk.DisplayName, AutomationProperties.GetName(personPicture), "The automation name is the contact's display name");

                VerifyContactInitials(new Contact { FirstName = "\u0905\u092E\u093F\u0924", LastName = "Shah" }, "", "Devanagari first name");
                VerifyContactInitials(new Contact { FirstName = "john", LastName = "doe" }, "JD", "Latin first and last name");
                VerifyContactInitials(new Contact { FirstName = "John", LastName = "\u738B" }, "J\u738B", "Latin first name with CJK last name");
                VerifyContactInitials(new Contact { FirstName = "Ann" }, "A", "First name only (via the contact display name)");
                VerifyContactInitials(new Contact { DisplayNameOverride = "   " }, "", "Blank display name");
                VerifyContactInitials(new Contact(), "", "Contact without names");

                var person = new PersonPicture { Contact = new Contact { FirstName = "john", LastName = "doe" } };
                Verify.AreEqual("JD", person.TemplateSettings.ActualInitials, "Contact initials");
                person.DisplayName = "Zed Quinn";
                Verify.AreEqual("ZQ", person.TemplateSettings.ActualInitials, "DisplayName wins over the contact");
                person.Initials = "XY";
                Verify.AreEqual("XY", person.TemplateSettings.ActualInitials, "Initials win over DisplayName");
                person.Initials = "";
                Verify.AreEqual("ZQ", person.TemplateSettings.ActualInitials, "Clearing Initials falls back to DisplayName");
                person.DisplayName = "";
                Verify.AreEqual("JD", person.TemplateSettings.ActualInitials, "Clearing DisplayName falls back to the contact");
                person.Contact = null;
                Verify.AreEqual("", person.TemplateSettings.ActualInitials, "Clearing the contact leaves no initials");
            });
        }

        [TestMethod]
        [TestProperty("Description", "On a loaded PersonPicture, BadgeGlyph and positive BadgeNumber values show the badge with the glyph or number, an empty glyph or a non-positive number hides it, the automation name follows, and the peer reports the PersonPicture class name.")]
        public void CheckPersonPictureTemplatedBadgeGlyphNumberAndPeer()
        {
            RunOnUI(() =>
            {
                var personPicture = new PersonPicture { DisplayName = "Jane Doe" };
                Content = personPicture;
                Content.UpdateLayout();

                var badgeGrid = Require<FrameworkElement>(VisualTreeUtils.FindVisualChildByName(personPicture, "BadgeGrid"), "BadgeGrid");
                var glyphIcon = Require<FontIcon>(VisualTreeUtils.FindVisualChildByName(personPicture, "BadgeGlyphIcon"), "BadgeGlyphIcon");
                var numberText = Require<TextBlock>(VisualTreeUtils.FindVisualChildByName(personPicture, "BadgeNumberTextBlock"), "BadgeNumberTextBlock");
                Verify.AreEqual(Visibility.Collapsed, badgeGrid.Visibility, "No badge initially");

                personPicture.BadgeGlyph = "\uE765";
                Verify.AreEqual("\uE765", glyphIcon.Glyph, "The badge shows the glyph");
                Verify.AreEqual(Visibility.Visible, badgeGrid.Visibility, "A glyph badge is visible");
                Verify.AreEqual("Jane Doe, icon", AutomationProperties.GetName(personPicture), "Automation name with a glyph badge");

                personPicture.BadgeGlyph = "";
                Verify.AreEqual("", glyphIcon.Glyph, "Clearing the glyph clears the badge glyph");
                Verify.AreEqual(Visibility.Collapsed, badgeGrid.Visibility, "Clearing the glyph hides the badge");
                Verify.AreEqual("Jane Doe", AutomationProperties.GetName(personPicture), "Automation name without a badge");

                personPicture.BadgeNumber = 7;
                Verify.AreEqual("7", numberText.Text, "The badge shows the number");
                Verify.AreEqual(Visibility.Visible, badgeGrid.Visibility, "A number badge is visible");

                personPicture.BadgeNumber = -3;
                Verify.AreEqual("", numberText.Text, "A negative number clears the badge text");
                Verify.AreEqual(Visibility.Collapsed, badgeGrid.Visibility, "A negative number hides the badge");
                Verify.AreEqual("Jane Doe", AutomationProperties.GetName(personPicture), "A negative number adds nothing to the automation name");

                personPicture.BadgeNumber = 21;
                Verify.AreEqual("21", numberText.Text, "Badge text for 21");
                Verify.AreEqual(Visibility.Visible, badgeGrid.Visibility, "Badge 21 is visible");
                Verify.AreEqual("Jane Doe, 21 items", AutomationProperties.GetName(personPicture), "Automation name for 21");

                personPicture.BadgeNumber = 22;
                Verify.AreEqual("22", numberText.Text, "Badge text for 22");
                Verify.AreEqual("Jane Doe, 22 items", AutomationProperties.GetName(personPicture), "Automation name for 22");

                personPicture.BadgeNumber = 0;
                Verify.AreEqual(Visibility.Collapsed, badgeGrid.Visibility, "BadgeNumber 0 hides the badge");

                var peer = FrameworkElementAutomationPeer.CreatePeerForElement(personPicture);
                Verify.IsNotNull(peer, "PersonPicture automation peer");
                if (peer != null)
                {
                    Verify.AreEqual(typeof(PersonPicture).FullName, peer.GetClassName(), "Peer class name");
                    Verify.AreEqual(AutomationControlType.Text, peer.GetAutomationControlType(), "Peer control type");
                    Verify.AreEqual("Jane Doe", peer.GetName(), "Peer name");
                }
            });
        }

        [TestMethod]
        [TestProperty("Description", "A BadgeImageSource set before the PersonPicture is loaded is shown as an image badge once the template is applied, is announced as an icon, and clearing it hides the badge.")]
        public void CheckPersonPictureBadgeImageSourceShowsImageBadge()
        {
            RunOnUI(() =>
            {
                var personPicture = new PersonPicture { DisplayName = "Jane Doe" };
                personPicture.BadgeImageSource = new BitmapImage(new Uri("ms-appx:/Assets/rating_set.png"));
                Verify.AreEqual("Jane Doe, icon", AutomationProperties.GetName(personPicture), "An image badge is announced as an icon");

                Content = personPicture;
                Content.UpdateLayout();

                var badgeGrid = Require<FrameworkElement>(VisualTreeUtils.FindVisualChildByName(personPicture, "BadgeGrid"), "BadgeGrid");
                var badgingEllipse = Require<Ellipse>(VisualTreeUtils.FindVisualChildByName(personPicture, "BadgingEllipse"), "BadgingEllipse");
                Verify.AreEqual(Visibility.Visible, badgeGrid.Visibility, "The image badge is visible");
                var brush = Require<ImageBrush>(badgingEllipse.Fill, "BadgingEllipse.Fill image brush");
                var source = Require<BitmapImage>(brush.ImageSource, "Badge image");
                Verify.IsTrue(source.UriSource.ToString().EndsWith("/Assets/rating_set.png", StringComparison.OrdinalIgnoreCase), "The badge shows BadgeImageSource (" + source.UriSource + ")");

                personPicture.BadgeImageSource = null;
                Verify.AreEqual(Visibility.Collapsed, badgeGrid.Visibility, "Clearing BadgeImageSource hides the badge");
                Verify.AreEqual("Jane Doe", AutomationProperties.GetName(personPicture), "Automation name without a badge");
            });
        }

        [TestMethod]
        [TestProperty("Description", "A screen reader gets the name that the app gives a picture in markup: in the property, in a style, with a label, or with a binding that delivers it after loading. A badge does not change it, also when it is the person's name itself. Without a name, the picture has its built-in name.")]
        public void CheckPersonPictureKeepsNameFromApp()
        {
            StackPanel root = null;
            PersonPicture Picture(string name) => (PersonPicture)root.FindName(name);

            void VerifyNames(string builtInName)
            {
                VerifyPeerName(builtInName, Picture("unnamed"), "A picture without a name");
                VerifyPeerName("Jane Doe, online", Picture("named"), "A name in the property");
                VerifyPeerName("Jane Doe", Picture("sameName"), "The person's name itself, after DisplayName");
                VerifyPeerName("Jane Doe", Picture("sameNameFirst"), "The person's name itself, before DisplayName");
                VerifyPeerName("Contact photo", Picture("styled"), "A name in a style");
                VerifyPeerName("Account owner", Picture("labeled"), "A name from a label");
                VerifyPeerName(builtInName, Picture("bound"), "A binding that has no name yet");
            }

            RunOnUI(() =>
            {
                // DisplayName comes first, except in one case. So the control has already set its built-in name when the one from
                // the app arrives.
                root = (StackPanel)XamlReader.Load(
                    @"<StackPanel xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
                                  xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'
                                  xmlns:controls='using:Microsoft.UI.Xaml.Controls'>
                        <StackPanel.Resources>
                            <Style x:Key='NamedStyle' TargetType='controls:PersonPicture'>
                                <Setter Property='AutomationProperties.Name' Value='Contact photo'/>
                            </Style>
                        </StackPanel.Resources>
                        <TextBlock x:Name='owner' Text='Account owner'/>
                        <controls:PersonPicture x:Name='unnamed' DisplayName='Jane Doe'/>
                        <controls:PersonPicture x:Name='named' DisplayName='Jane Doe' AutomationProperties.Name='Jane Doe, online'/>
                        <controls:PersonPicture x:Name='sameName' DisplayName='Jane Doe' AutomationProperties.Name='Jane Doe'/>
                        <controls:PersonPicture x:Name='sameNameFirst' AutomationProperties.Name='Jane Doe' DisplayName='Jane Doe'/>
                        <controls:PersonPicture x:Name='styled' DisplayName='Jane Doe' Style='{StaticResource NamedStyle}'/>
                        <controls:PersonPicture x:Name='labeled' DisplayName='Jane Doe' AutomationProperties.LabeledBy='{Binding ElementName=owner}'/>
                        <controls:PersonPicture x:Name='bound' DisplayName='Jane Doe' AutomationProperties.Name='{Binding}'/>
                    </StackPanel>");
                Content = root;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUI(() =>
            {
                VerifyNames("Jane Doe");

                foreach (var personPicture in root.Children.OfType<PersonPicture>())
                {
                    personPicture.BadgeNumber = 5;
                }

                VerifyNames("Jane Doe, 5 items");

                Picture("bound").DataContext = "Jane Doe, away";
            });

            IdleSynchronizer.Wait();

            RunOnUI(() => VerifyPeerName("Jane Doe, away", Picture("bound"), "A name that the binding delivered after loading"));
        }

        [TestMethod]
        [TestProperty("Description", "A loaded picture keeps the name that the app gives it in code when the badge changes, also when that is the person's name itself. When the app takes the name away, a screen reader gets the built-in one at once, and the property has it again with the next change. A label that the app sets, changes or takes away counts at once too. A picture and a text that are the label of each other still have a name.")]
        public void CheckPersonPictureNameFromAppAfterLoading()
        {
            RunOnUI(() =>
            {
                var personPicture = new PersonPicture { DisplayName = "Jane Doe" };
                var label = new TextBlock { Text = "Account owner" };
                var otherLabel = new TextBlock { Text = "Project contact" };
                Content = new StackPanel { Children = { personPicture, label, otherLabel } };
                Content.UpdateLayout();

                // ListView has this order too: it applies the template of a new item before x:Bind gives the names and labels.
                AutomationProperties.SetName(personPicture, "Jane Doe");
                personPicture.BadgeNumber = 5;
                VerifyPeerName("Jane Doe", personPicture, "The person's name itself from code, with a badge");

                personPicture.ClearValue(AutomationProperties.NameProperty);
                VerifyPeerName("Jane Doe, 5 items", personPicture, "After the app took its name away");

                personPicture.BadgeNumber = 7;
                Verify.AreEqual("Jane Doe, 7 items", AutomationProperties.GetName(personPicture), "The property has the built-in name again");

                AutomationProperties.SetLabeledBy(personPicture, label);
                VerifyPeerName("Account owner", personPicture, "A label from code");

                AutomationProperties.SetLabeledBy(personPicture, otherLabel);
                VerifyPeerName("Project contact", personPicture, "Another label from code");

                personPicture.ClearValue(AutomationProperties.LabeledByProperty);
                VerifyPeerName("Jane Doe, 7 items", personPicture, "After the app took its label away");

                AutomationProperties.SetLabeledBy(personPicture, label);
                AutomationProperties.SetLabeledBy(label, personPicture);
                VerifyPeerName("Jane Doe, 7 items", personPicture, "A picture and a text that are the label of each other");
            });
        }

        [TestMethod]
        [TestProperty("Description", "A contact thumbnail is decoded to the control size along its shorter side and shown as the photo; replacing the contact with one of the same Id keeps the current photo until the new one is loaded, while a contact with a new Id and no picture removes it.")]
        public void CheckPersonPictureContactThumbnailLoadsAndSameIdKeepsPhoto()
        {
            var landscape = CreatePng(40, 20);
            var portrait = CreatePng(20, 40);

            PersonPicture personPicture = null;
            VisualStateGroup commonStates = null;
            ImageBrush brush = null;
            long sourceToken = 0;
            var photoShown = new ManualResetEvent(false);
            var photoReplaced = new ManualResetEvent(false);
            VisualStateChangedEventHandler onStateChanged = (sender, args) =>
            {
                if (args.NewState != null && args.NewState.Name == "Photo")
                {
                    photoShown.Set();
                }
            };

            try
            {
                RunOnUI(() =>
                {
                    personPicture = new PersonPicture();
                    Content = personPicture;
                    Content.UpdateLayout();
                    Verify.AreEqual(96.0, personPicture.Height, "Default PersonPicture size");

                    commonStates = CommonStates(personPicture);
                    commonStates.CurrentStateChanged += onStateChanged;

                    personPicture.Contact = new Contact { Id = "c1", FirstName = "Ann", LastName = "Lee", Thumbnail = landscape };
                    Verify.AreEqual("AL", personPicture.TemplateSettings.ActualInitials, "Initials of the first contact");
                    Verify.IsNull(personPicture.TemplateSettings.ActualImageBrush, "No photo until the thumbnail is loaded");
                    Verify.AreEqual("Initials", commonStates.CurrentState?.Name, "Initials are shown while the thumbnail loads");
                });

                Verify.IsTrue(photoShown.WaitOne(LoadTimeout), "The first contact's thumbnail is shown");

                RunOnUI(() =>
                {
                    brush = Require<ImageBrush>(personPicture.TemplateSettings.ActualImageBrush, "ActualImageBrush");
                    var photo = Require<BitmapImage>(brush.ImageSource, "Photo of the first contact");
                    Verify.AreEqual(Stretch.UniformToFill, brush.Stretch, "The photo fills the circle");
                    Verify.AreEqual(DecodePixelType.Logical, photo.DecodePixelType, "Decode size is in logical pixels");
                    Verify.AreEqual(96, photo.DecodePixelHeight, "A landscape image is decoded to the control height");
                    Verify.AreEqual(0, photo.DecodePixelWidth, "A landscape image keeps its aspect ratio (no decode width)");

                    sourceToken = brush.RegisterPropertyChangedCallback(ImageBrush.ImageSourceProperty, (sender, property) => photoReplaced.Set());

                    personPicture.Contact = new Contact { Id = "c1", Thumbnail = portrait };
                    var stillShown = Require<BitmapImage>(Require<ImageBrush>(personPicture.TemplateSettings.ActualImageBrush, "ActualImageBrush after the same-Id contact").ImageSource, "Photo right after the same-Id contact");
                    Verify.AreEqual(96, stillShown.DecodePixelHeight, "The same-Id contact keeps showing the current (landscape) photo");
                    Verify.AreEqual(0, stillShown.DecodePixelWidth, "Still the landscape photo");
                    Verify.AreEqual("Photo", commonStates.CurrentState?.Name, "The photo state is kept");
                });

                Verify.IsTrue(photoReplaced.WaitOne(LoadTimeout), "The same-Id contact's thumbnail replaces the photo");

                RunOnUI(() =>
                {
                    var photo = Require<BitmapImage>(brush.ImageSource, "Photo of the same-Id contact");
                    Verify.AreEqual(96, photo.DecodePixelWidth, "A portrait image is decoded to the control width");
                    Verify.AreEqual(0, photo.DecodePixelHeight, "A portrait image keeps its aspect ratio (no decode height)");

                    personPicture.Contact = new Contact { Id = "c3", FirstName = "Cy", LastName = "Doe" };
                    Verify.IsNull(personPicture.TemplateSettings.ActualImageBrush, "A new contact without a picture removes the photo");
                    Verify.AreEqual("CD", personPicture.TemplateSettings.ActualInitials, "Initials of the new contact");
                    Verify.AreEqual("Initials", commonStates.CurrentState?.Name, "The new contact shows its initials");
                });
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    if (commonStates != null)
                    {
                        commonStates.CurrentStateChanged -= onStateChanged;
                    }
                    if (brush != null && sourceToken != 0)
                    {
                        brush.UnregisterPropertyChangedCallback(ImageBrush.ImageSourceProperty, sourceToken);
                    }
                    Content = null;
                });
            }
        }

        [TestMethod]
        [TestProperty("Description", "While a contact picture is still being opened, replacing the contact or unloading the PersonPicture cancels the pending open; the replacement contact's initials are shown without a photo.")]
        public void CheckPersonPicturePendingContactPictureIsCancelled()
        {
            var replacedPicture = new ControlledPictureReference();
            var unloadedPicture = new ControlledPictureReference();
            PersonPicture personPicture = null;

            try
            {
                RunOnUI(() =>
                {
                    personPicture = new PersonPicture();
                    Content = personPicture;
                    Content.UpdateLayout();

                    personPicture.Contact = new Contact { Id = "p1", FirstName = "Ann", LastName = "Lee", Thumbnail = replacedPicture };
                    Verify.AreEqual(1, replacedPicture.OpenCount, "The contact picture is opened once");
                    Verify.AreEqual("AL", personPicture.TemplateSettings.ActualInitials, "Initials while the picture is opened");
                    Verify.IsFalse(replacedPicture.CancelRequested.WaitOne(0), "The open is pending, not cancelled");

                    personPicture.Contact = new Contact { Id = "p2", FirstName = "Bo", LastName = "Ray" };
                });

                Verify.IsTrue(replacedPicture.CancelRequested.WaitOne(LoadTimeout), "Replacing the contact cancels the pending picture open");

                RunOnUI(() =>
                {
                    Verify.AreEqual("BR", personPicture.TemplateSettings.ActualInitials, "Initials of the replacement contact");
                    Verify.IsNull(personPicture.TemplateSettings.ActualImageBrush, "The replacement contact has no photo");
                    Verify.AreEqual("Initials", CommonStates(personPicture).CurrentState?.Name, "The replacement contact shows its initials");

                    // A second PersonPicture: the first one's cancelled open completes asynchronously and is not part of
                    // the unload scenario.
                    personPicture = new PersonPicture();
                    Content = personPicture;
                    Content.UpdateLayout();
                    personPicture.Contact = new Contact { Id = "p3", FirstName = "Cy", LastName = "Doe", Thumbnail = unloadedPicture };
                    Verify.AreEqual(1, unloadedPicture.OpenCount, "The loaded PersonPicture's contact picture is opened once");
                    Verify.IsFalse(unloadedPicture.CancelRequested.WaitOne(0), "The loaded PersonPicture's open is pending");

                    Content = null;
                });
                IdleSynchronizer.Wait();

                Verify.IsTrue(unloadedPicture.CancelRequested.WaitOne(LoadTimeout), "Unloading the PersonPicture cancels the pending picture open");
            }
            finally
            {
                // Let nothing stay pending after the test.
                replacedPicture.Fail(new OperationCanceledException("test cleanup"));
                unloadedPicture.Fail(new OperationCanceledException("test cleanup"));
                RunOnUIThread.Execute(() => Content = null);
            }
        }

        [TestMethod]
        [TestProperty("Description", "A contact picture that fails to open, whose stream is too large to read, or whose stream read fails is ignored: the PersonPicture keeps showing the contact's initials without a photo, and a later contact with a valid picture still shows its photo, also with PreferSmallImage set.")]
        public void CheckPersonPictureContactPictureLoadFailuresKeepInitials()
        {
            PersonPicture personPicture = null;
            VisualStateGroup commonStates = null;
            var photoShown = new ManualResetEvent(false);
            VisualStateChangedEventHandler onStateChanged = (sender, args) =>
            {
                if (args.NewState != null && args.NewState.Name == "Photo")
                {
                    photoShown.Set();
                }
            };

            var openFails = new ControlledPictureReference();
            var tooLarge = new ControlledPictureReference();
            var tooLargeStream = new UnreadableStream(ulong.MaxValue, failReads: false);
            var readFails = new ControlledPictureReference();
            var readFailsStream = new UnreadableStream(16, failReads: true);

            try
            {
                RunOnUI(() =>
                {
                    personPicture = new PersonPicture();
                    Content = personPicture;
                    Content.UpdateLayout();
                    commonStates = CommonStates(personPicture);
                    commonStates.CurrentStateChanged += onStateChanged;
                });

                // The open itself fails.
                ShowContactWithFailingPicture(personPicture, "f1", "Ann", "Lee", openFails, () => openFails.Fail(new InvalidOperationException("The picture cannot be opened")), openFails.CompletionHandled);
                VerifyInitialsWithoutPhoto(personPicture, "AL", "Picture that fails to open");

                // The opened stream reports a size above 4 GB, which BitmapImage.SetSourceAsync rejects as an invalid argument.
                ShowContactWithFailingPicture(personPicture, "f2", "Bo", "Ray", tooLarge, () => tooLarge.Complete(tooLargeStream), tooLargeStream.SizeRead);
                VerifyInitialsWithoutPhoto(personPicture, "BR", "Picture stream larger than 4 GB");

                // The opened stream cannot be read, so the asynchronous SetSourceAsync fails.
                ShowContactWithFailingPicture(personPicture, "f3", "Cy", "Doe", readFails, () => readFails.Complete(readFailsStream), readFailsStream.ReadAttempted);
                VerifyInitialsWithoutPhoto(personPicture, "CD", "Picture stream whose read fails");

                Verify.IsFalse(photoShown.WaitOne(0), "No photo was shown for any failing picture");

                RunOnUI(() =>
                {
                    personPicture.PreferSmallImage = true;
                    personPicture.Contact = new Contact { Id = "f4", FirstName = "Di", LastName = "Fox", Thumbnail = CreatePng(20, 20) };
                });
                Verify.IsTrue(photoShown.WaitOne(LoadTimeout), "A valid picture after the failures is shown (with PreferSmallImage)");
                RunOnUI(() =>
                {
                    var brush = Require<ImageBrush>(personPicture.TemplateSettings.ActualImageBrush, "ActualImageBrush of the valid picture");
                    Require<BitmapImage>(brush.ImageSource, "Photo of the valid picture");
                });
            }
            finally
            {
                openFails.Fail(new OperationCanceledException("test cleanup"));
                tooLarge.Fail(new OperationCanceledException("test cleanup"));
                readFails.Fail(new OperationCanceledException("test cleanup"));
                RunOnUIThread.Execute(() =>
                {
                    if (commonStates != null)
                    {
                        commonStates.CurrentStateChanged -= onStateChanged;
                    }
                    Content = null;
                });
            }
        }

        [TestMethod]
        [TestProperty("Description", "A picture that arrives after the contact has changed is not shown for the person who came next: when two pictures were being opened and the first one was called off, when the picture was already being read, and when the contact was taken away and a DisplayName took its place. That person keeps the initials and the name for a screen reader.")]
        public void CheckPersonPictureIgnoresPictureOfEarlierContact()
        {
            PersonPicture personPicture = null;

            try
            {
                Log.Comment("Ann's picture is called off for Bob, and then Cat comes while Bob's picture is being opened");
                var ann = new HeldPicture(40, 20);
                var bob = new HeldPicture(20, 40);
                ShowAnn(ann);
                Verify.IsFalse(ann.Reference.CancelRequested.WaitOne(0), "Precondition: Ann's open is pending");
                RunOnUI(() => personPicture.Contact = new Contact { Id = "b", FirstName = "Bob", LastName = "Ray", Thumbnail = bob.Reference });
                Verify.IsTrue(ann.Reference.CancelRequested.WaitOne(LoadTimeout), "Setting Bob cancels Ann's pending picture open");
                ann.Open();
                Verify.IsFalse(bob.Reference.CancelRequested.WaitOne(0), "Precondition: Bob's open is pending");
                RunOnUI(() => personPicture.Contact = new Contact { Id = "c", FirstName = "Cat", LastName = "Fox" });
                Verify.IsTrue(bob.Reference.CancelRequested.WaitOne(LoadTimeout), "Setting Cat cancels Bob's pending picture open");
                bob.Open();
                bob.Read();
                VerifyPersonWithoutPhoto("CF", "Cat Fox", "Cat, after Bob's picture has arrived");

                Log.Comment("Cat comes while Ann's picture is being read");
                ann = new HeldPicture(40, 20);
                ShowAnn(ann);
                ann.Open();
                RunOnUI(() =>
                {
                    Verify.IsTrue(ann.IsBeingRead, "Precondition: Ann's picture is being read");
                    personPicture.Contact = new Contact { Id = "c", FirstName = "Cat", LastName = "Fox" };
                });
                ann.Read();
                VerifyPersonWithoutPhoto("CF", "Cat Fox", "Cat, after Ann's picture has arrived");

                Log.Comment("Ann is taken away while her picture is being opened, and Dan comes with a DisplayName");
                ann = new HeldPicture(40, 20);
                ShowAnn(ann);
                Verify.IsFalse(ann.Reference.CancelRequested.WaitOne(0), "Precondition: Ann's open is pending");
                RunOnUI(() =>
                {
                    personPicture.Contact = null;
                    personPicture.DisplayName = "Dan Orr";
                });
                Verify.IsTrue(ann.Reference.CancelRequested.WaitOne(LoadTimeout), "Clearing Contact cancels Ann's pending picture open");
                ann.Open();
                ann.Read();
                VerifyPersonWithoutPhoto("DO", "Dan Orr", "Dan, after Ann's picture has arrived");
            }
            finally
            {
                RunOnUIThread.Execute(() => Content = null);
            }

            void ShowAnn(HeldPicture picture)
            {
                RunOnUI(() =>
                {
                    personPicture = new PersonPicture();
                    Content = personPicture;
                    Content.UpdateLayout();
                    personPicture.Contact = new Contact { Id = "a", FirstName = "Ann", LastName = "Lee", Thumbnail = picture.Reference };
                });
            }

            void VerifyPersonWithoutPhoto(string initials, string name, string what)
            {
                VerifyInitialsWithoutPhoto(personPicture, initials, what);
                RunOnUI(() => Verify.AreEqual(name, AutomationProperties.GetName(personPicture), what + ": the name for a screen reader"));
            }
        }

        [TestMethod]
        [TestProperty("Description", "When the pictures of three contacts are read at the same time and arrive in another order, only the one of the current contact is shown, and one that comes after it does not replace it. It is also shown when other properties change before it arrives, when the same contact is set again, and when the PersonPicture is taken out of the page and brought back.")]
        public void CheckPersonPictureShowsPictureOfCurrentContactInAnyOrder()
        {
            var ann = new HeldPicture(20, 40);
            var bob = new HeldPicture(20, 40);
            var cy = new HeldPicture(40, 20);
            PersonPicture personPicture = null;
            VisualStateGroup commonStates = null;
            Contact contactOfCy = null;
            var photoShown = new ManualResetEvent(false);
            VisualStateChangedEventHandler onStateChanged = (sender, args) =>
            {
                if (args.NewState != null && args.NewState.Name == "Photo")
                {
                    photoShown.Set();
                }
            };

            try
            {
                RunOnUI(() =>
                {
                    personPicture = new PersonPicture();
                    Content = personPicture;
                    Content.UpdateLayout();
                    personPicture.Contact = new Contact { Id = "a", FirstName = "Ann", LastName = "Lee", Thumbnail = ann.Reference };
                });
                ann.Open();
                RunOnUI(() => personPicture.Contact = new Contact { Id = "b", FirstName = "Bob", LastName = "Ray", Thumbnail = bob.Reference });
                bob.Open();
                RunOnUI(() =>
                {
                    contactOfCy = new Contact { Id = "c", FirstName = "Cy", LastName = "Doe", Thumbnail = cy.Reference };
                    personPicture.Contact = contactOfCy;
                });
                cy.Open();
                RunOnUI(() => Verify.IsTrue(ann.IsBeingRead && bob.IsBeingRead && cy.IsBeingRead, "Precondition: all three pictures are being read"));

                bob.Read();
                VerifyInitialsWithoutPhoto(personPicture, "CD", "Cy, after Bob's picture has arrived");

                RunOnUI(() =>
                {
                    personPicture.Contact = contactOfCy;
                    personPicture.PreferSmallImage = true;
                    personPicture.DisplayName = "Dan Orr";
                    personPicture.Initials = "XY";
                    personPicture.ProfilePicture = new BitmapImage();
                    personPicture.ProfilePicture = null;
                    Content = null;
                });
                IdleSynchronizer.Wait();
                RunOnUI(() =>
                {
                    Content = personPicture;
                    Content.UpdateLayout();
                    commonStates = CommonStates(personPicture);
                    Verify.AreEqual("Initials", commonStates.CurrentState?.Name, "Precondition: initials are shown before Cy's photo arrives");
                    commonStates.CurrentStateChanged += onStateChanged;
                });

                cy.Read();
                Verify.IsTrue(photoShown.WaitOne(LoadTimeout), "Cy's photo is shown");
                VerifyPhotoOfCy("Cy, after his own picture has arrived");

                ann.Read();
                VerifyPhotoOfCy("Cy, after Ann's picture has arrived last");
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    if (commonStates != null)
                    {
                        commonStates.CurrentStateChanged -= onStateChanged;
                    }
                    Content = null;
                });
            }

            // Only Cy's picture is wider than it is tall, so only that one is decoded to the height of the control.
            void VerifyPhotoOfCy(string what)
            {
                RunOnUI(() =>
                {
                    var brush = Require<ImageBrush>(personPicture.TemplateSettings.ActualImageBrush, what + ": ActualImageBrush");
                    var photo = Require<BitmapImage>(brush.ImageSource, what + ": the photo");
                    Verify.AreEqual(96, photo.DecodePixelHeight, what + ": it is the wide picture");
                    Verify.AreEqual(0, photo.DecodePixelWidth, what + ": it is not a tall one");
                    Verify.AreEqual("Photo", CommonStates(personPicture).CurrentState?.Name, what + ": the photo is shown");
                    Verify.AreEqual("Cy Doe", AutomationProperties.GetName(personPicture), what + ": the name for a screen reader");
                });
            }
        }

        [TestMethod]
        [TestProperty("Description", "When a PersonPicture's size is changed and restored within one layout pass, its SizeChanged reports no change and the control keeps its size and initials font size.")]
        public void CheckPersonPictureSizeRestoredWithinLayoutPassKeepsSize()
        {
            RunOnUI(() =>
            {
                var personPicture = new PersonPicture { DisplayName = "Jane Doe", HorizontalAlignment = HorizontalAlignment.Center, VerticalAlignment = VerticalAlignment.Center };
                var host = new Grid { Width = 300, Height = 300 };
                host.Children.Add(personPicture);
                Content = host;
                Content.UpdateLayout();

                var initials = Require<TextBlock>(VisualTreeUtils.FindVisualChildByName(personPicture, "InitialsTextBlock"), "InitialsTextBlock");
                Verify.AreEqual(96.0, personPicture.ActualWidth, "Default PersonPicture width");
                double initialsFontSize = initials.FontSize;
                Verify.IsTrue(Math.Abs(96.0 * 0.42 - initialsFontSize) < 1e-4, "Initials font size is 42% of the size (" + initialsFontSize.ToString(CultureInfo.InvariantCulture) + ")");

                // The effective viewport pass of a layout runs before its SizeChanged events, so restoring the size
                // there leaves one queued SizeChanged whose previous and new sizes are equal.
                bool restorePending = false;
                int unchangedSizeEvents = 0;
                TypedEventHandler<FrameworkElement, EffectiveViewportChangedEventArgs> onViewportChanged = (sender, args) =>
                {
                    if (restorePending)
                    {
                        restorePending = false;
                        personPicture.Width = 96;
                        personPicture.Height = 96;
                    }
                };
                SizeChangedEventHandler onSizeChanged = (sender, args) =>
                {
                    if (args.PreviousSize == args.NewSize)
                    {
                        unchangedSizeEvents++;
                    }
                };

                personPicture.EffectiveViewportChanged += onViewportChanged;
                personPicture.SizeChanged += onSizeChanged;
                try
                {
                    Content.UpdateLayout();
                    restorePending = true;
                    personPicture.Width = 48;
                    personPicture.Height = 48;
                    Content.UpdateLayout();
                }
                finally
                {
                    personPicture.EffectiveViewportChanged -= onViewportChanged;
                    personPicture.SizeChanged -= onSizeChanged;
                }

                Verify.IsFalse(restorePending, "Precondition: the size was restored during the layout pass");
                Verify.AreEqual(1, unchangedSizeEvents, "Precondition: one SizeChanged reported equal previous and new sizes");
                // A SizeChanged without a size change must leave the control as it is: these fail if the control resizes
                // itself on such an event (for example to 0 or to the intermediate 48) or rescales its initials.
                Verify.AreEqual(96.0, personPicture.Width, "Width is kept");
                Verify.AreEqual(96.0, personPicture.Height, "Height is kept");
                Verify.AreEqual(96.0, personPicture.ActualWidth, "Actual width is kept");
                Verify.AreEqual(initialsFontSize, initials.FontSize, "Initials font size is kept");
            });
            RunOnUIThread.Execute(() => Content = null);
        }

        // Shows a contact whose picture is 'picture', then makes the picture fail with 'fail' and waits until the
        // control has received the failure ('consumed': the open's completion handler ran, or the control read the
        // opened stream) and, with two more UI ticks, finished the handling it queued on the UI thread.
        private static void ShowContactWithFailingPicture(PersonPicture personPicture, string id, string firstName, string lastName,
            ControlledPictureReference picture, Action fail, ManualResetEvent consumed)
        {
            RunOnUI(() =>
            {
                personPicture.Contact = new Contact { Id = id, FirstName = firstName, LastName = lastName, Thumbnail = picture };
                Verify.AreEqual(1, picture.OpenCount, id + ": the contact picture is opened once");
            });

            fail();
            Verify.IsTrue(consumed.WaitOne(LoadTimeout), id + ": the control receives the picture failure");
            RunOnUI(() => { });
            IdleSynchronizer.Wait();
            RunOnUI(() => { });
        }

        private static void VerifyInitialsWithoutPhoto(PersonPicture personPicture, string initials, string what)
        {
            RunOnUI(() =>
            {
                Verify.AreEqual(initials, personPicture.TemplateSettings.ActualInitials, what + ": the contact's initials");
                Verify.IsNull(personPicture.TemplateSettings.ActualImageBrush, what + ": no photo");
                Verify.AreEqual("Initials", CommonStates(personPicture).CurrentState?.Name, what + ": the initials are shown");
            });
        }

        // A contact picture whose open the test controls: OpenReadAsync returns an operation that stays pending until
        // the test completes or fails it, that reports when the caller cancels it, and that reports when the caller's
        // completion handler has run.
        private sealed class ControlledPictureReference : IRandomAccessStreamReference
        {
            private readonly TaskCompletionSource<IRandomAccessStreamWithContentType> m_result =
                new TaskCompletionSource<IRandomAccessStreamWithContentType>(TaskCreationOptions.RunContinuationsAsynchronously);
            private int m_openCount;

            public ManualResetEvent CancelRequested { get; } = new ManualResetEvent(false);
            public ManualResetEvent CompletionHandled { get; } = new ManualResetEvent(false);

            public int OpenCount => Volatile.Read(ref m_openCount);

            public IAsyncOperation<IRandomAccessStreamWithContentType> OpenReadAsync()
            {
                Interlocked.Increment(ref m_openCount);
                var operation = AsyncInfo.Run(async token =>
                {
                    var cancelled = new TaskCompletionSource<bool>(TaskCreationOptions.RunContinuationsAsynchronously);
                    using (token.Register(() =>
                    {
                        CancelRequested.Set();
                        cancelled.TrySetResult(true);
                    }))
                    {
                        await Task.WhenAny(m_result.Task, cancelled.Task);
                    }
                    token.ThrowIfCancellationRequested();
                    return await m_result.Task;
                });
                return new ObservedOperation(operation, CompletionHandled);
            }

            public void Complete(IRandomAccessStreamWithContentType stream)
            {
                m_result.TrySetResult(stream);
            }

            public void Fail(Exception error)
            {
                m_result.TrySetException(error);
            }
        }

        // Forwards to the real operation and signals 'handlerRan' once the caller's Completed handler has returned.
        private sealed class ObservedOperation : IAsyncOperation<IRandomAccessStreamWithContentType>
        {
            private readonly IAsyncOperation<IRandomAccessStreamWithContentType> m_inner;
            private readonly ManualResetEvent m_handlerRan;
            private AsyncOperationCompletedHandler<IRandomAccessStreamWithContentType> m_handler;

            public ObservedOperation(IAsyncOperation<IRandomAccessStreamWithContentType> inner, ManualResetEvent handlerRan)
            {
                m_inner = inner;
                m_handlerRan = handlerRan;
            }

            public AsyncOperationCompletedHandler<IRandomAccessStreamWithContentType> Completed
            {
                get
                {
                    return m_handler;
                }
                set
                {
                    m_handler = value;
                    m_inner.Completed = (operation, status) =>
                    {
                        try
                        {
                            value?.Invoke(this, status);
                        }
                        finally
                        {
                            m_handlerRan.Set();
                        }
                    };
                }
            }

            public uint Id => m_inner.Id;
            public AsyncStatus Status => m_inner.Status;
            public Exception ErrorCode => m_inner.ErrorCode;
            public IRandomAccessStreamWithContentType GetResults() => m_inner.GetResults();
            public void Cancel() => m_inner.Cancel();
            public void Close() => m_inner.Close();
        }

        // An opened picture stream that cannot be decoded: it either reports 'size' (a size above 4 GB is rejected
        // before reading) or fails every read.
        private sealed class UnreadableStream : IRandomAccessStreamWithContentType
        {
            private readonly ulong m_size;
            private readonly bool m_failReads;

            public UnreadableStream(ulong size, bool failReads)
            {
                m_size = size;
                m_failReads = failReads;
            }

            public ManualResetEvent SizeRead { get; } = new ManualResetEvent(false);
            public ManualResetEvent ReadAttempted { get; } = new ManualResetEvent(false);

            public string ContentType => "image/png";
            public bool CanRead => true;
            public bool CanWrite => false;
            public ulong Position => 0;

            public ulong Size
            {
                get
                {
                    SizeRead.Set();
                    return m_size;
                }
                set
                {
                    throw new NotSupportedException();
                }
            }

            public IAsyncOperationWithProgress<IBuffer, uint> ReadAsync(IBuffer buffer, uint count, InputStreamOptions options)
            {
                ReadAttempted.Set();
                if (m_failReads)
                {
                    return AsyncInfo.Run<IBuffer, uint>((token, progress) => Task.FromException<IBuffer>(new InvalidOperationException("The picture stream cannot be read")));
                }
                return AsyncInfo.Run<IBuffer, uint>((token, progress) => Task.FromResult(buffer));
            }

            public IRandomAccessStream CloneStream() => throw new NotSupportedException();
            public IInputStream GetInputStreamAt(ulong position) => throw new NotSupportedException();
            public IOutputStream GetOutputStreamAt(ulong position) => throw new NotSupportedException();
            public void Seek(ulong position) { }
            public IAsyncOperationWithProgress<uint, uint> WriteAsync(IBuffer buffer) => throw new NotSupportedException();
            public IAsyncOperation<bool> FlushAsync() => throw new NotSupportedException();
            public void Dispose() { }
        }

        // A contact picture that arrives in two steps, each one when the test says so: it is opened, and then it is read.
        private sealed class HeldPicture : IRandomAccessStreamWithContentType
        {
            private readonly IBuffer m_png;
            private HeldRead m_read;

            public HeldPicture(uint width, uint height)
            {
                using (var stream = CreatePng(width, height).OpenReadAsync().AsTask().Result)
                {
                    uint size = (uint)stream.Size;
                    m_png = stream.ReadAsync(new global::Windows.Storage.Streams.Buffer(size), size, InputStreamOptions.None).AsTask().Result;
                }
            }

            public ControlledPictureReference Reference { get; } = new ControlledPictureReference();
            public bool IsBeingRead => m_read != null;

            // Ends the open, and waits until the control has dealt with it. If the control has called the open off, that is what it
            // hears.
            public void Open()
            {
                Reference.Complete(this);
                Verify.IsTrue(Reference.CompletionHandled.WaitOne(LoadTimeout), "The control hears that the open has ended");
                RunOnUI(() => { });
            }

            // Ends the read, if the control has started one, and waits until the control has dealt with the picture. The image takes it
            // inside of Finish, so it is being decoded when the wait begins. The control hears of the end before the next frame.
            public void Read()
            {
                RunOnUI(() => m_read?.Finish());
                IdleSynchronizer.Wait();
                RunOnUIThread.WaitForTick();
            }

            public string ContentType => "image/png";
            public bool CanRead => true;
            public bool CanWrite => false;
            public ulong Position => 0;

            public ulong Size
            {
                get
                {
                    return m_png.Length;
                }
                set
                {
                    throw new NotSupportedException();
                }
            }

            public IAsyncOperationWithProgress<IBuffer, uint> ReadAsync(IBuffer buffer, uint count, InputStreamOptions options)
            {
                m_read = new HeldRead(m_png);
                return m_read;
            }

            public IRandomAccessStream CloneStream() => throw new NotSupportedException();
            public IInputStream GetInputStreamAt(ulong position) => throw new NotSupportedException();
            public IOutputStream GetOutputStreamAt(ulong position) => throw new NotSupportedException();
            public void Seek(ulong position) { }
            public IAsyncOperationWithProgress<uint, uint> WriteAsync(IBuffer buffer) => throw new NotSupportedException();
            public IAsyncOperation<bool> FlushAsync() => throw new NotSupportedException();
            public void Dispose() { }
        }

        // A read that is pending until the test calls Finish. The reader's completion handler runs inside of that call.
        private sealed class HeldRead : IAsyncOperationWithProgress<IBuffer, uint>
        {
            private readonly IBuffer m_result;

            public HeldRead(IBuffer result)
            {
                m_result = result;
            }

            public void Finish()
            {
                Status = AsyncStatus.Completed;
                Completed(this, Status);
            }

            public AsyncOperationWithProgressCompletedHandler<IBuffer, uint> Completed { get; set; }
            public AsyncOperationProgressHandler<IBuffer, uint> Progress { get; set; }
            public uint Id => 1;
            public AsyncStatus Status { get; private set; } = AsyncStatus.Started;
            public Exception ErrorCode => null;
            public IBuffer GetResults() => m_result;
            public void Cancel() { }
            public void Close() { }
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

        // Checks the name that a screen reader gets.
        private static void VerifyPeerName(string expected, PersonPicture personPicture, string what)
        {
            Verify.AreEqual(expected, FrameworkElementAutomationPeer.CreatePeerForElement(personPicture).GetName(), what);
        }

        private static string Words(int count)
        {
            return string.Join(" ", Enumerable.Range(0, count).Select(i => ((char)('A' + i)).ToString()));
        }

        private static string Describe(string text)
        {
            return string.Join(" ", text.Select(c => "U+" + ((int)c).ToString("X4", CultureInfo.InvariantCulture)));
        }

        private static string InitialsOf(string displayName)
        {
            return new PersonPicture { DisplayName = displayName }.TemplateSettings.ActualInitials;
        }

        private static void VerifyInitials(string displayName, string expected)
        {
            string actual = InitialsOf(displayName);
            Verify.AreEqual(expected, actual, "Initials of [" + Describe(displayName) + "]: expected [" + Describe(expected) + "], actual [" + Describe(actual) + "]");
        }

        // Non-ASCII upper-casing goes through the C runtime's locale-dependent towupper, so these initials are
        // compared without case.
        private static void VerifyInitialsIgnoringCase(string displayName, string expected)
        {
            VerifyEqualIgnoringCase(expected, InitialsOf(displayName), "Initials of [" + Describe(displayName) + "]");
        }

        private static void VerifyEqualIgnoringCase(string expected, string actual, string what)
        {
            Verify.IsTrue(string.Equals(expected, actual, StringComparison.OrdinalIgnoreCase),
                what + ": expected [" + Describe(expected) + "], actual [" + Describe(actual) + "]");
        }

        private static void VerifyContactInitials(Contact contact, string expected, string what)
        {
            var personPicture = new PersonPicture { Contact = contact };
            Verify.AreEqual(expected, personPicture.TemplateSettings.ActualInitials, what);
        }

        private static VisualStateGroup CommonStates(PersonPicture personPicture)
        {
            var root = Require<FrameworkElement>(VisualTreeUtils.FindVisualChildByName(personPicture, "RootGrid"), "RootGrid");
            return Require<VisualStateGroup>(VisualStateManager.GetVisualStateGroups(root).FirstOrDefault(g => g.Name == "CommonStates"), "CommonStates group");
        }

        // Encodes a solid PNG of the given size into memory, as a stream reference usable as a contact thumbnail.
        private static RandomAccessStreamReference CreatePng(uint width, uint height)
        {
            var stream = new InMemoryRandomAccessStream();
            var create = BitmapEncoder.CreateAsync(BitmapEncoder.PngEncoderId, stream).AsTask();
            Verify.IsTrue(create.Wait(LoadTimeout), "Creating the PNG encoder");
            var encoder = create.Result;
            var pixels = Enumerable.Repeat((byte)0xFF, (int)(width * height * 4)).ToArray();
            encoder.SetPixelData(BitmapPixelFormat.Bgra8, BitmapAlphaMode.Premultiplied, width, height, 96, 96, pixels);
            Verify.IsTrue(encoder.FlushAsync().AsTask().Wait(LoadTimeout), "Encoding the PNG");
            Verify.IsTrue(stream.Size > 0, "The PNG stream has content");
            stream.Seek(0);
            return RandomAccessStreamReference.CreateFromStream(stream);
        }
    }
}
