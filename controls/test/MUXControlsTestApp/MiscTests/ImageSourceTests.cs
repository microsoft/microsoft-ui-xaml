// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using System.Collections.Generic;

using MUXControlsTestApp.Utilities;

using Microsoft.UI.Xaml.Media;
using Microsoft.UI.Xaml.Media.Imaging;

using WEX.TestExecution;
using WEX.TestExecution.Markup;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    [TestClass]
    public class ImageSourceTests : ApiTestBase
    {
        // Scenario: an app registers a callback for UriSource and then changes UriSource. No image is loaded, because the source is not in the tree.
        // Expected: each change calls the callback once, and UriSource has the new value then. Setting the same URI again does not call it.
        [TestMethod]
        public void VerifyUriSourceChangeCallsRegisteredCallback()
        {
            RunOnUIThread.Execute(() =>
            {
                var bitmap = new BitmapImage();
                VerifyUriSourceCallback(bitmap, BitmapImage.UriSourceProperty, () => bitmap.UriSource, uri => bitmap.UriSource = uri);

                var svg = new SvgImageSource();
                VerifyUriSourceCallback(svg, SvgImageSource.UriSourceProperty, () => svg.UriSource, uri => svg.UriSource = uri);
            });
        }

        private static void VerifyUriSourceCallback(ImageSource source, DependencyProperty uriSourceProperty, Func<Uri> getUri, Action<Uri> setUri)
        {
            string type = source.GetType().Name;
            var first = new Uri("ms-appx:///first.png");
            var second = new Uri("ms-appx:///second.png");
            var seen = new List<Uri>();
            long token = source.RegisterPropertyChangedCallback(uriSourceProperty, (_, _) => seen.Add(getUri()));

            setUri(first);
            VerifyCalledOnce(first, "set");

            setUri(second);
            VerifyCalledOnce(second, "replaced");

            setUri(second);
            Verify.AreEqual(0, seen.Count, $"{type}: the callback should not be called when UriSource is set to the same URI again.");
            seen.Clear();

            setUri(null);
            VerifyCalledOnce(null, "cleared");

            source.UnregisterPropertyChangedCallback(uriSourceProperty, token);

            void VerifyCalledOnce(Uri expected, string change)
            {
                Verify.AreEqual(1, seen.Count, $"{type}: the callback should be called once when UriSource is {change}.");
                foreach (Uri uri in seen)
                {
                    Verify.AreEqual(expected, uri, $"{type}: UriSource should have the new value in the callback when it is {change}.");
                }
                seen.Clear();
            }
        }
    }
}
