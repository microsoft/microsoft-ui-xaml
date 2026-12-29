// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Common;
using MUXControlsTestApp.Utilities;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Controls.Primitives;
using Microsoft.UI.Xaml.Markup;
using Microsoft.UI.Xaml.Media;
using System.Linq;
using System.Collections.Generic;
using System.Threading;
using MUXControlsTestApp;
using Windows.Foundation;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    [TestClass]
    public class AutoSuggestBoxTests : ApiTestBase
    {
        [TestMethod]
        [TestProperty("Ignore", "True")] // TODO 29616803: Disabled after converting MUXControlsTestApp to a desktop .NET 5 app.  Re-enable when fixed.
        public void VerifyAutoSuggestBoxCornerRadius()
        {
            var autoSuggestBox = SetupAutoSuggestBox();

            RunOnUIThread.Execute(() =>
            {
                autoSuggestBox.CornerRadius = new CornerRadius(2);
                autoSuggestBox.Focus(FocusState.Keyboard);
                autoSuggestBox.Text = "123";
                autoSuggestBox.MaxHeight = 32;
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                var textBox = TestUtilities.FindDescendents<TextBox>(autoSuggestBox).Where(e => e.Name == "TextBox").Single();

                // Flyout might open differently and as such flip corner radii values
                Verify.IsTrue(new CornerRadius(2, 2, 0, 0) == textBox.CornerRadius || new CornerRadius(0,0,2,2) == textBox.CornerRadius);

                var overlayCornerRadius = new CornerRadius(0, 0, 0, 0);
                var radius = App.Current.Resources["OverlayCornerRadius"];
                if (radius != null)
                {
                    overlayCornerRadius = (CornerRadius)radius;
                }
                var popup = VisualTreeHelper.GetOpenPopupsForXamlRoot(autoSuggestBox.XamlRoot).Last();
                var popupBorder = popup.Child as Border;

                // Flyout might open differently and as such flip corner radii values
                Verify.IsTrue(new CornerRadius(0, 0, overlayCornerRadius.BottomRight, overlayCornerRadius.BottomLeft) == popupBorder.CornerRadius
                    || new CornerRadius(overlayCornerRadius.TopRight, overlayCornerRadius.TopLeft, 0, 0) == popupBorder.CornerRadius);
            });
        }

        [TestMethod]
        public void VerifyCornerRadiusAfterPopupTransformChanges()
        {
            VerifyCornerRadiusAfterPopupPlacementChanges(useDefaultTemplate: false);
        }

        [TestMethod]
        public void VerifyCornerRadiusAfterDefaultPopupOffsetChanges()
        {
            VerifyCornerRadiusAfterPopupPlacementChanges(useDefaultTemplate: true);
        }

        private void VerifyCornerRadiusAfterPopupPlacementChanges(bool useDefaultTemplate)
        {
            AutoSuggestBox autoSuggestBox = null;
            TextBox textBox = null;
            Popup popup = null;
            Border popupBorder = null;
            var inputRadius = new CornerRadius(8);
            var popupRadius = new CornerRadius(6);
            Size popupSize = default;
            bool openedAbove = false;

            RunOnUIThread.Execute(() =>
            {
                autoSuggestBox = new AutoSuggestBox
                {
                    CornerRadius = inputRadius,
                    Width = 240,
                    ItemsSource = new[] { "One", "Two" },
                };
                if (useDefaultTemplate)
                {
                    autoSuggestBox.VerticalAlignment = VerticalAlignment.Center;
                }
                else
                {
                    autoSuggestBox.Template = (ControlTemplate)XamlReader.Load(@"
                        <ControlTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
                                         xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'
                                         TargetType='AutoSuggestBox'>
                            <Grid x:Name='LayoutRoot'>
                                <TextBox x:Name='TextBox' CornerRadius='{TemplateBinding CornerRadius}'/>
                                <Popup x:Name='SuggestionsPopup'>
                                    <Border x:Name='SuggestionsContainer' Height='80'>
                                        <Border.RenderTransform>
                                            <TranslateTransform x:Name='UpwardTransform'/>
                                        </Border.RenderTransform>
                                        <ListView x:Name='SuggestionsList'/>
                                    </Border>
                                </Popup>
                            </Grid>
                        </ControlTemplate>");
                }
                autoSuggestBox.Resources["OverlayCornerRadius"] = popupRadius;
                AutoSuggestBoxHelper.SetKeepInteriorCornersSquare(autoSuggestBox, true);
            });

            TestUtilities.SetAsVisualTreeRoot(autoSuggestBox);
            RunOnUIThread.Execute(() => autoSuggestBox.IsSuggestionListOpen = true);
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                textBox = TestUtilities.FindDescendents<TextBox>(autoSuggestBox).Single(e => e.Name == "TextBox");
                popup = VisualTreeHelper.GetOpenPopupsForXamlRoot(autoSuggestBox.XamlRoot)
                    .Single(p => p.Name == "SuggestionsPopup");
                popupBorder = (Border)popup.Child;
                Verify.AreEqual(!useDefaultTemplate, popupBorder.RenderTransform is TranslateTransform,
                    "The default template should use the popup offset, and the custom template should use its transform.");
                popupSize = new Size(popupBorder.ActualWidth, popupBorder.ActualHeight);
                Verify.IsGreaterThan(popupSize.Height, 0.0);

                openedAbove = PopupRelativeY() < 0;
                VerifyPopupPlacement(openedAbove);

                // Move the popup using the property native placement updates for this template.
                MovePopupTo(openedAbove ? 40 : -120);
            });
            RunOnUIThread.WaitForTick();
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() =>
            {
                VerifyPopupPlacement(!openedAbove);
                MovePopupTo(openedAbove ? -120 : 40);
            });
            RunOnUIThread.WaitForTick();
            IdleSynchronizer.Wait();
            using var popupClosed = new AutoResetEvent(false);
            try
            {
                RunOnUIThread.Execute(() =>
                {
                    VerifyPopupPlacement(openedAbove);
                    popup.Closed += OnPopupClosed;
                    autoSuggestBox.IsSuggestionListOpen = false;
                });

                // Corner restoration runs in the Closed handler, which can follow dispatcher idle.
                TestUtilities.WaitForEvent(popupClosed);
            }
            finally
            {
                RunOnUIThread.Execute(() => popup.Closed -= OnPopupClosed);
            }
            IdleSynchronizer.Wait();
            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(inputRadius, textBox.CornerRadius);
                Verify.AreEqual(popupRadius, popupBorder.CornerRadius);
            });

            void OnPopupClosed(object sender, object args) => popupClosed.Set();

            void MovePopupTo(double y)
            {
                var offset = y - PopupRelativeY();
                if (useDefaultTemplate)
                {
                    popup.VerticalOffset += offset;
                }
                else
                {
                    var transform = (TranslateTransform)popupBorder.RenderTransform;
                    transform.Y += offset;
                }
            }

            double PopupRelativeY() => popupBorder.TransformToVisual(textBox).TransformPoint(new Point()).Y;

            void VerifyPopupPlacement(bool isAbove)
            {
                var expectedInputRadius = isAbove ? new CornerRadius(0, 0, 8, 8) : new CornerRadius(8, 8, 0, 0);
                var expectedPopupRadius = isAbove ? new CornerRadius(6, 6, 0, 0) : new CornerRadius(0, 0, 6, 6);
                Verify.IsTrue(autoSuggestBox.IsSuggestionListOpen);
                Verify.AreEqual(isAbove, PopupRelativeY() < 0);
                Verify.AreEqual(popupSize, new Size(popupBorder.ActualWidth, popupBorder.ActualHeight));
                Verify.AreEqual(expectedInputRadius, textBox.CornerRadius, "The TextBox should have square corners on the popup edge.");
                Verify.AreEqual(expectedPopupRadius, popupBorder.CornerRadius, "The popup should have square corners on the TextBox edge.");
            }
        }

        [TestMethod]
        public void VerifyVisualTree()
        {
            var autoSuggestBox = SetupAutoSuggestBox();
            VisualTreeTestHelper.VerifyVisualTree(root: autoSuggestBox, verificationFileNamePrefix: "AutoSuggestBox");
        }

        private AutoSuggestBox SetupAutoSuggestBox()
        {
            AutoSuggestBox autoSuggestBox = null;
            RunOnUIThread.Execute(() =>
            {
                autoSuggestBox = new AutoSuggestBox();
                List<string> suggestions = new List<string>
                {
                    "Item 1", "Item 2", "Item 3"
                };
                autoSuggestBox.ItemsSource = suggestions;
                autoSuggestBox.Width = 400;
            });
            TestUtilities.SetAsVisualTreeRoot(autoSuggestBox);
            Verify.IsNotNull(autoSuggestBox);
            return autoSuggestBox;
        }

    }
}
