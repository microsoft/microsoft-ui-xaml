// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using Common;
using System.Collections.Generic;
using Windows.Foundation;
using Microsoft.UI.Xaml.Controls;
using MUXControlsTestApp.Utilities;
using Microsoft.UI.Xaml.Controls;
using SymbolIconSource = Microsoft.UI.Xaml.Controls.SymbolIconSource;
using PathIconSource = Microsoft.UI.Xaml.Controls.PathIconSource;
using BitmapIconSource = Microsoft.UI.Xaml.Controls.BitmapIconSource;
using FontIconSource = Microsoft.UI.Xaml.Controls.FontIconSource;
using Microsoft.UI.Xaml.Media;
using Microsoft.UI.Xaml.Media.Imaging;
using Microsoft.UI.Xaml.Controls.AnimatedVisuals;
using System.Runtime.InteropServices;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{

    [TestClass]
    public class InfoBadgeTests : ApiTestBase
    {
        [TestMethod]
        public void InfoBadgeDisplayKindTest()
        {
            Verify.Fail("Staging pilot drill: intentional failure (reverted by the pilot)");
            InfoBadge infoBadge = null;
            SymbolIconSource symbolIconSource = null;
            RunOnUIThread.Execute(() =>
            {
                infoBadge = new InfoBadge();
                symbolIconSource = new SymbolIconSource();
                symbolIconSource.Symbol = Symbol.Setting;

                Content = infoBadge;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                FrameworkElement textBlock = infoBadge.FindVisualChildByName("ValueTextBlock");
                Verify.IsNotNull(textBlock, "The underlying value text block could not be retrieved");

                FrameworkElement iconViewBox = infoBadge.FindVisualChildByName("IconPresenter");
                Verify.IsNotNull(textBlock, "The underlying icon presenter view box could not be retrieved");

                Verify.AreEqual(Visibility.Collapsed, textBlock.Visibility, "The value text block should be initally collapsed since the default value is -1");
                Verify.AreEqual(Visibility.Collapsed, iconViewBox.Visibility, "The icon presenter should be initally collapsed since the default value is null");

                infoBadge.IconSource = symbolIconSource;
                Content.UpdateLayout();

                Verify.AreEqual(Visibility.Collapsed, textBlock.Visibility, "The value text block should be initally collapsed since the default value is -1");
                Verify.AreEqual(Visibility.Visible, iconViewBox.Visibility, "The icon presenter should be visible since we've set the icon source property and value is -1");

                infoBadge.Value = 10;
                Content.UpdateLayout();

                Verify.AreEqual(Visibility.Visible, textBlock.Visibility, "The value text block should be visible since the value is set to 10");
                Verify.AreEqual(Visibility.Collapsed, iconViewBox.Visibility, "The icon presenter should be collapsed since we've set the icon source property but value is not -1");

                infoBadge.IconSource = null;
                Content.UpdateLayout();

                Verify.AreEqual(Visibility.Visible, textBlock.Visibility, "The value text block should be visible since the value is set to 10");
                Verify.AreEqual(Visibility.Collapsed, iconViewBox.Visibility, "The icon presenter should be collapsed since the icon source property is null");

                infoBadge.Value = -1;
                Content.UpdateLayout();

                Verify.AreEqual(Visibility.Collapsed, textBlock.Visibility, "The value text block should be collapsed since the value is set to -1");
                Verify.AreEqual(Visibility.Collapsed, iconViewBox.Visibility, "The icon presenter should be collapsed since the value is set to null");
            });
        }

        [TestMethod]
        public void InfoBadgeSupportsAllIconTypes()
        {
            InfoBadge infoBadge = null;
            SymbolIconSource symbolIconSource = null;
            PathIconSource pathIconSource = null;
            AnimatedIconSource animatedIconSource = null;
            BitmapIconSource bitmapIconSource = null;
            ImageIconSource imageIconSource = null;
            FontIconSource fontIconSource = null;

            RunOnUIThread.Execute(() =>
            {
                infoBadge = new InfoBadge();
                symbolIconSource = new SymbolIconSource();
                symbolIconSource.Symbol = Symbol.Setting;

                fontIconSource = new FontIconSource();
                fontIconSource.Glyph = "99+";
                fontIconSource.FontFamily = new FontFamily("XamlAutoFontFamily");

                bitmapIconSource = new BitmapIconSource();
                bitmapIconSource.ShowAsMonochrome = false;
                Uri bitmapUri = new Uri("ms-appx:/Assets/ingredient1.png");
                bitmapIconSource.UriSource = bitmapUri;

                imageIconSource = new ImageIconSource();
                var imageUri = new Uri("https://raw.githubusercontent.com/DiemenDesign/LibreICONS/master/svg-color/libre-camera-panorama.svg");
                imageIconSource.ImageSource = new SvgImageSource(imageUri);

                pathIconSource = new PathIconSource();
                var geometry = new RectangleGeometry();
                geometry.Rect = new Rect { Width = 5, Height = 2, X = 0, Y = 0 };
                pathIconSource.Data = geometry;

                animatedIconSource = new AnimatedIconSource();
                animatedIconSource.Source = new AnimatedSettingsVisualSource();

                Content = infoBadge;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Log.Comment("Switch to Symbol Icon");
                infoBadge.IconSource = symbolIconSource;
                Content.UpdateLayout();

                Log.Comment("Switch to Path Icon");
                infoBadge.IconSource = pathIconSource;
                Content.UpdateLayout();

                Log.Comment("Switch to Font Icon");
                infoBadge.IconSource = fontIconSource;
                Content.UpdateLayout();

                Log.Comment("Switch to bitmap Icon");
                infoBadge.IconSource = bitmapIconSource;
                Content.UpdateLayout();

                Log.Comment("Switch to Image Icon");
                infoBadge.IconSource = imageIconSource;
                Content.UpdateLayout();

                Log.Comment("Switch to Animated Icon");
                infoBadge.IconSource = animatedIconSource;
                Content.UpdateLayout();
            });
        }

        // Scenario: a loaded InfoBadge (Value -1) gets, one after another, a FontIconSource, SymbolIconSource,
        //           ImageIconSource, BitmapIconSource, AnimatedIconSource (with a FallbackIconSource) and PathIconSource that
        //           each have their own Foreground brush; then a FontIconSource, AnimatedIconSource and PathIconSource
        //           without a Foreground (and without a fallback).
        // Expected: TemplateSettings.IconElement is the matching icon element type, carries the icon source's own
        //           properties (glyph, symbol, URI, data, animated source, fallback) and exactly the icon source's
        //           Foreground brush; when the icon source has no Foreground (or no fallback), the icon element has no
        //           local Foreground (or FallbackIconSource) value, so it keeps inheriting the InfoBadge's foreground.
        // A failure means: SharedHelpers::MakeIconElementFrom drops or overwrites the Foreground (or the fallback icon)
        //           of an icon source, so an InfoBadge (or TabViewItem/TeachingTip/TitleBar/SwipeItem) icon has the wrong color.
        [TestMethod]
        [TestProperty("Description", "Verifies the InfoBadge icon element created from each IconSource type carries the icon source's Foreground and fallback.")]
        public void InfoBadgeIconElementTakesIconSourceForeground()
        {
            InfoBadge infoBadge = null;
            RunOnUIThread.Execute(() =>
            {
                infoBadge = new InfoBadge();
                Content = infoBadge;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                try
                {
                    Verify.AreEqual(-1, infoBadge.Value, "Precondition: the InfoBadge shows its icon, not a value");

                    var fontBrush = new SolidColorBrush(Microsoft.UI.Colors.Red);
                    var fontIconSource = new FontIconSource() { Glyph = "\uE700", FontSize = 20, Foreground = fontBrush };
                    var fontIcon = SetIconSource<FontIcon>(infoBadge, fontIconSource, "FontIconSource");
                    if (fontIcon != null)
                    {
                        Verify.AreEqual("\uE700", fontIcon.Glyph, "FontIcon.Glyph");
                        Verify.AreEqual(20.0, fontIcon.FontSize, "FontIcon.FontSize");
                        VerifySameObject(fontBrush, fontIcon.Foreground, "FontIcon.Foreground is the FontIconSource's brush");
                    }

                    var symbolBrush = new SolidColorBrush(Microsoft.UI.Colors.Green);
                    var symbolIconSource = new SymbolIconSource() { Symbol = Symbol.Setting, Foreground = symbolBrush };
                    var symbolIcon = SetIconSource<SymbolIcon>(infoBadge, symbolIconSource, "SymbolIconSource");
                    if (symbolIcon != null)
                    {
                        Verify.AreEqual(Symbol.Setting, symbolIcon.Symbol, "SymbolIcon.Symbol");
                        VerifySameObject(symbolBrush, symbolIcon.Foreground, "SymbolIcon.Foreground is the SymbolIconSource's brush");
                    }

                    var imageBrush = new SolidColorBrush(Microsoft.UI.Colors.Blue);
                    var imageIconSource = new ImageIconSource() { Foreground = imageBrush };
                    var imageIcon = SetIconSource<ImageIcon>(infoBadge, imageIconSource, "ImageIconSource");
                    if (imageIcon != null)
                    {
                        Verify.IsNull(imageIcon.Source, "ImageIcon.Source stays null for an ImageIconSource without ImageSource");
                        VerifySameObject(imageBrush, imageIcon.Foreground, "ImageIcon.Foreground is the ImageIconSource's brush");
                    }

                    var bitmapBrush = new SolidColorBrush(Microsoft.UI.Colors.Yellow);
                    var bitmapUri = new Uri("ms-appx:/Assets/ingredient1.png");
                    var bitmapIconSource = new BitmapIconSource() { UriSource = bitmapUri, ShowAsMonochrome = false, Foreground = bitmapBrush };
                    var bitmapIcon = SetIconSource<BitmapIcon>(infoBadge, bitmapIconSource, "BitmapIconSource");
                    if (bitmapIcon != null)
                    {
                        Verify.AreEqual(bitmapUri, bitmapIcon.UriSource, "BitmapIcon.UriSource");
                        Verify.IsFalse(bitmapIcon.ShowAsMonochrome, "BitmapIcon.ShowAsMonochrome");
                        VerifySameObject(bitmapBrush, bitmapIcon.Foreground, "BitmapIcon.Foreground is the BitmapIconSource's brush");
                    }

                    var animatedBrush = new SolidColorBrush(Microsoft.UI.Colors.Purple);
                    var animatedSource = new AnimatedSettingsVisualSource();
                    var fallbackIconSource = new SymbolIconSource() { Symbol = Symbol.Accept };
                    var animatedIconSource = new AnimatedIconSource() { Source = animatedSource, FallbackIconSource = fallbackIconSource, Foreground = animatedBrush };
                    var animatedIcon = SetIconSource<AnimatedIcon>(infoBadge, animatedIconSource, "AnimatedIconSource");
                    if (animatedIcon != null)
                    {
                        VerifySameObject(animatedSource, animatedIcon.Source, "AnimatedIcon.Source is the AnimatedIconSource's source");
                        VerifySameObject(fallbackIconSource, animatedIcon.FallbackIconSource, "AnimatedIcon.FallbackIconSource is the AnimatedIconSource's fallback");
                        VerifySameObject(animatedBrush, animatedIcon.Foreground, "AnimatedIcon.Foreground is the AnimatedIconSource's brush");
                    }

                    var pathBrush = new SolidColorBrush(Microsoft.UI.Colors.Orange);
                    var geometry = new RectangleGeometry() { Rect = new Rect(0, 0, 5, 2) };
                    var pathIconSource = new PathIconSource() { Data = geometry, Foreground = pathBrush };
                    var pathIcon = SetIconSource<PathIcon>(infoBadge, pathIconSource, "PathIconSource");
                    if (pathIcon != null)
                    {
                        VerifySameObject(geometry, pathIcon.Data, "PathIcon.Data is the PathIconSource's geometry");
                        VerifySameObject(pathBrush, pathIcon.Foreground, "PathIcon.Foreground is the PathIconSource's brush");
                    }

                    // Icon sources without a Foreground (or fallback) must not set one on the icon element.
                    var plainFontIcon = SetIconSource<FontIcon>(infoBadge, new FontIconSource() { Glyph = "\uE701" }, "FontIconSource without Foreground");
                    if (plainFontIcon != null)
                    {
                        Verify.AreEqual("\uE701", plainFontIcon.Glyph, "FontIcon.Glyph without Foreground");
                        Verify.AreEqual(DependencyProperty.UnsetValue, plainFontIcon.ReadLocalValue(IconElement.ForegroundProperty),
                            "A FontIconSource without Foreground leaves the FontIcon's Foreground unset");
                    }

                    var plainAnimatedIcon = SetIconSource<AnimatedIcon>(infoBadge, new AnimatedIconSource() { Source = new AnimatedSettingsVisualSource() },
                        "AnimatedIconSource without Foreground and fallback");
                    if (plainAnimatedIcon != null)
                    {
                        Verify.IsNull(plainAnimatedIcon.FallbackIconSource, "An AnimatedIconSource without fallback gives no FallbackIconSource");
                        Verify.AreEqual(DependencyProperty.UnsetValue, plainAnimatedIcon.ReadLocalValue(AnimatedIcon.FallbackIconSourceProperty),
                            "An AnimatedIconSource without fallback leaves FallbackIconSource unset");
                        Verify.AreEqual(DependencyProperty.UnsetValue, plainAnimatedIcon.ReadLocalValue(IconElement.ForegroundProperty),
                            "An AnimatedIconSource without Foreground leaves the AnimatedIcon's Foreground unset");
                    }

                    var plainPathIcon = SetIconSource<PathIcon>(infoBadge, new PathIconSource() { Data = new RectangleGeometry() { Rect = new Rect(0, 0, 3, 3) } },
                        "PathIconSource without Foreground");
                    if (plainPathIcon != null)
                    {
                        Verify.AreEqual(DependencyProperty.UnsetValue, plainPathIcon.ReadLocalValue(IconElement.ForegroundProperty),
                            "A PathIconSource without Foreground leaves the PathIcon's Foreground unset");
                    }
                }
                catch (Exception e)
                {
                    Verify.Fail("Unexpected exception on the UI thread: " + e);
                }
                finally
                {
                    infoBadge.IconSource = null;
                    Content = null;
                }
            });
            IdleSynchronizer.Wait();
        }

        // Sets the InfoBadge's IconSource and returns its TemplateSettings.IconElement as T (null after a failed check).
        private static T SetIconSource<T>(InfoBadge infoBadge, IconSource iconSource, string context) where T : IconElement
        {
            infoBadge.IconSource = iconSource;
            infoBadge.UpdateLayout();
            IconElement iconElement = infoBadge.TemplateSettings.IconElement;
            Verify.IsNotNull(iconElement, context + ": TemplateSettings.IconElement is set");
            Verify.IsTrue(iconElement is T, context + ": TemplateSettings.IconElement is a " + typeof(T).Name + " (actual " + iconElement?.GetType().Name + ")");
            return iconElement as T;
        }

        // Compares COM identity: the projection may return a new wrapper for an object that is read back.
        private static void VerifySameObject(object expected, object actual, string message)
        {
            Verify.IsNotNull(actual, message + " (not null)");
            if (actual == null)
            {
                return;
            }
            IntPtr expectedIdentity = GetIdentity(expected);
            IntPtr actualIdentity = GetIdentity(actual);
            try
            {
                Verify.AreEqual(expectedIdentity, actualIdentity, message);
            }
            finally
            {
                if (expectedIdentity != IntPtr.Zero) { Marshal.Release(expectedIdentity); }
                if (actualIdentity != IntPtr.Zero) { Marshal.Release(actualIdentity); }
            }
        }

        private static IntPtr GetIdentity(object value)
        {
            var iidIUnknown = new Guid("00000000-0000-0000-C000-000000000046");
            int hr = ((WinRT.IWinRTObject)value).NativeObject.TryAs(iidIUnknown, out IntPtr identity);
            Verify.IsTrue(hr >= 0 && identity != IntPtr.Zero, "IUnknown of " + value.GetType().Name);
            return identity;
        }

        [TestMethod]
        public void InfoBadgeValueLessThanNegativeOneCrashes()
        {
            InfoBadge infoBadge = null;
            RunOnUIThread.Execute(() =>
            {
                infoBadge = new InfoBadge();
                Content = infoBadge;
                Content.UpdateLayout();
            });

            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.Throws<Exception>(() => { infoBadge.Value = -10; });
            });
        }
    }
}
