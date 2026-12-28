// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Common;
using System;
using System.Collections.Generic;
using System.Collections.ObjectModel;
using System.Diagnostics;
using System.Globalization;
using System.Linq;
using System.Runtime.InteropServices;
using System.Threading;
using Microsoft.UI;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Automation.Provider;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Controls.Primitives;
using Microsoft.UI.Xaml.Input;
using Microsoft.UI.Xaml.Markup;
using Microsoft.UI.Xaml.Media;
using MUXControlsTestApp.Utilities;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;

using AccessibilitySettings = global::Windows.UI.ViewManagement.AccessibilitySettings;
using UISettings = global::Windows.UI.ViewManagement.UISettings;
using UIElementType = global::Windows.UI.ViewManagement.UIElementType;
using WinColor = global::Windows.UI.Color;
using XamlPath = Microsoft.UI.Xaml.Shapes.Path;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    // Behavior of the pen configuration flyout (InkToolbarPenConfigurationControl): template parts an app can
    // re-template, palette and size changes, palettes that are not directly bindable or change while shown,
    // high contrast, app-supplied configuration content for a custom pen, and the related tool-button,
    // size-slider peer, flyout-style and stencil-event contracts.
    [TestClass]
    public class InkToolbarPenConfigurationTests : ApiTestBase
    {
        private const int E_INVALIDARG = unchecked((int)0x80070057);
        private const string HighContrastItemTemplateKey = "HighContrastItemTemplate";

        // ------------------------------------------------------------------------------------------
        // Template parts
        // ------------------------------------------------------------------------------------------

        // Without a pen button (the eraser flavour of the control) the stock template drops the colour heading
        // and palette from RootElement, keeps the size controls, and leaves the sample stroke unpainted because
        // there is neither a pen nor a toolbar to take a colour and width from.
        [TestMethod]
        public void PenConfigurationWithoutPenButtonRemovesPaletteAndLeavesPreviewUnpainted()
        {
            RunOnUIThread.Execute(() =>
            {
                var configuration = new InkToolbarPenConfigurationControl();
                Content = configuration;
                Content.UpdateLayout();

                var root = configuration.FindVisualChildByName("RootElement") as Grid;
                Verify.IsNotNull(root, "The stock template should realize the RootElement grid.");
                if (root == null)
                {
                    return;
                }

                VerifyChildNames(new[] { "PenStrokeWidthTitle", "StrokePreviewGrid", "PenStrokeWidthSlider" }, root,
                    "Only the size heading, the preview and the size slider should remain in RootElement.");
                Verify.IsNull(configuration.FindVisualChildByName("PenColorPaletteTitle"), "The colour heading should be removed.");
                Verify.IsNull(configuration.FindVisualChildByName("PenColorPalette"), "The colour palette should be removed.");
                Verify.IsNull(configuration.PenButton, "No pen button was supplied.");

                var sizeTitle = configuration.FindVisualChildByName("PenStrokeWidthTitle") as TextBlock;
                var slider = configuration.FindVisualChildByName("PenStrokeWidthSlider");
                Verify.IsNotNull(sizeTitle, "The size heading should be realized.");
                Verify.IsNotNull(slider, "The size slider should be kept.");
                if (sizeTitle == null || slider == null)
                {
                    return;
                }
                Verify.AreEqual("Size", sizeTitle.Text, "The size heading should be localized.");
                Verify.AreEqual("Pen Size", AutomationProperties.GetName(slider), "The size slider should get its accessible name.");

                var canvas = configuration.FindVisualChildByName("StrokePreviewCanvas") as Canvas;
                Verify.IsNotNull(canvas, "The preview canvas should be realized.");
                if (canvas == null)
                {
                    return;
                }
                Verify.AreEqual(1, canvas.Children.Count, "The preview canvas should hold exactly one sample stroke.");
                var stroke = canvas.Children.FirstOrDefault() as XamlPath;
                Verify.IsNotNull(stroke, "The sample stroke should be a Path.");
                if (stroke == null)
                {
                    return;
                }
                Verify.IsNull(stroke.Stroke, "Without a pen or toolbar the sample stroke should stay unpainted.");
            });
        }

        // An app template whose RootElement holds both stroke-width sliders keeps the one for the current mode
        // and removes the other; a slider that is not a direct child of RootElement is left alone.
        [TestMethod]
        public void PenConfigurationRemovesTheUnusedStrokeWidthSlider()
        {
            const string bothSliders =
                "<Grid x:Name='RootElement'>" +
                "<TextBlock x:Name='PenColorPaletteTitle' Text='Colours' />" +
                "<GridView x:Name='PenColorPalette' />" +
                "<Slider x:Name='PenStrokeWidthSlider' />" +
                "<Slider x:Name='EraserStrokeWidthSlider' />" +
                "</Grid>";
            const string nestedEraserSlider =
                "<Grid x:Name='RootElement'>" +
                "<Slider x:Name='PenStrokeWidthSlider' />" +
                "<Border x:Name='EraserSliderHost'><Slider x:Name='EraserStrokeWidthSlider' /></Border>" +
                "</Grid>";

            RunOnUIThread.Execute(() =>
            {
                // Pen mode: the eraser slider goes, the palette is configured from the pen.
                var pen = new InkToolbarBallpointPenButton { Palette = CreateBrushes(3) };
                var penConfiguration = new InkToolbarPenConfigurationControl { Template = LoadTemplate(bothSliders) };
                penConfiguration.SetValue(InkToolbarPenConfigurationControl.PenButtonProperty, pen);
                ShowConfiguration(penConfiguration, pen);

                var penRoot = penConfiguration.FindVisualChildByName("RootElement") as Grid;
                Verify.IsNotNull(penRoot, "The app template's RootElement should be realized (pen mode).");
                if (penRoot != null)
                {
                    VerifyChildNames(new[] { "PenColorPaletteTitle", "PenColorPalette", "PenStrokeWidthSlider" }, penRoot,
                        "With a pen button only the eraser slider should be removed.");
                }
                var penPalette = penConfiguration.FindVisualChildByName("PenColorPalette") as ListViewBase;
                Verify.IsNotNull(penPalette, "The palette should stay in pen mode.");
                if (penPalette != null)
                {
                    VerifyColors(pen.Palette.Select(ColorOf).ToList(), penPalette, "The palette should list the pen's colours in order");
                }

                // Eraser mode: the pen slider goes, and so do the colour heading and palette.
                var eraserConfiguration = new InkToolbarPenConfigurationControl { Template = LoadTemplate(bothSliders) };
                Content = eraserConfiguration;
                Content.UpdateLayout();

                var eraserRoot = eraserConfiguration.FindVisualChildByName("RootElement") as Grid;
                Verify.IsNotNull(eraserRoot, "The app template's RootElement should be realized (eraser mode).");
                if (eraserRoot != null)
                {
                    VerifyChildNames(new[] { "EraserStrokeWidthSlider" }, eraserRoot,
                        "Without a pen button the pen slider, colour heading and palette should be removed.");
                }

                // A slider nested below RootElement is not one of its children, so it is not removed.
                var nestedPen = new InkToolbarBallpointPenButton { Palette = CreateBrushes(2) };
                var nestedConfiguration = new InkToolbarPenConfigurationControl { Template = LoadTemplate(nestedEraserSlider) };
                nestedConfiguration.SetValue(InkToolbarPenConfigurationControl.PenButtonProperty, nestedPen);
                ShowConfiguration(nestedConfiguration, nestedPen);

                var nestedRoot = nestedConfiguration.FindVisualChildByName("RootElement") as Grid;
                Verify.IsNotNull(nestedRoot, "The nested template's RootElement should be realized.");
                if (nestedRoot != null)
                {
                    VerifyChildNames(new[] { "PenStrokeWidthSlider", "EraserSliderHost" }, nestedRoot,
                        "RootElement's own children should be unchanged when the other slider is nested.");
                }
                Verify.IsNotNull(nestedConfiguration.FindVisualChildByName("EraserStrokeWidthSlider"),
                    "A nested eraser slider should not be removed.");
                Content = null;
            });
        }

        // An app template may leave out the palette or the preview. Without a palette the pen still gets its size
        // controls; without a preview a palette selection still updates the pen.
        [TestMethod]
        public void PenConfigurationTemplateWithoutPaletteOrPreview()
        {
            const string noPalette =
                "<Grid x:Name='RootElement'>" +
                "<TextBlock x:Name='PenStrokeWidthTitle' Text='Unlocalized size' />" +
                "<Slider x:Name='PenStrokeWidthSlider' />" +
                "</Grid>";
            const string noPreview =
                "<Grid x:Name='RootElement'>" +
                "<GridView x:Name='PenColorPalette' />" +
                "<Slider x:Name='PenStrokeWidthSlider' />" +
                "</Grid>";

            RunOnUIThread.Execute(() =>
            {
                var pen = new InkToolbarBallpointPenButton { Palette = CreateBrushes(3) };
                var withoutPalette = new InkToolbarPenConfigurationControl { Template = LoadTemplate(noPalette) };
                withoutPalette.SetValue(InkToolbarPenConfigurationControl.PenButtonProperty, pen);
                ShowConfiguration(withoutPalette, pen);

                Verify.AreEqual(pen, withoutPalette.PenButton, "The pen button should stay bound.");
                Verify.IsNull(withoutPalette.FindVisualChildByType<ListViewBase>(), "The template has no palette.");
                var sizeTitle = withoutPalette.FindVisualChildByName("PenStrokeWidthTitle") as TextBlock;
                var slider = withoutPalette.FindVisualChildByName("PenStrokeWidthSlider");
                Verify.IsNotNull(sizeTitle, "The size heading should be realized.");
                Verify.IsNotNull(slider, "The size slider should be realized.");
                if (sizeTitle == null || slider == null)
                {
                    return;
                }
                Verify.AreEqual("Size", sizeTitle.Text, "The size heading should still be localized without a palette.");
                Verify.AreEqual("Pen Size", AutomationProperties.GetName(slider), "The size slider should still be named without a palette.");

                var brushes = CreateBrushes(4);
                var otherPen = new InkToolbarBallpointPenButton { Palette = brushes, SelectedBrushIndex = 0 };
                var withoutPreview = new InkToolbarPenConfigurationControl { Template = LoadTemplate(noPreview) };
                withoutPreview.SetValue(InkToolbarPenConfigurationControl.PenButtonProperty, otherPen);
                ShowConfiguration(withoutPreview, otherPen);

                var palette = withoutPreview.FindVisualChildByName("PenColorPalette") as ListViewBase;
                Verify.IsNotNull(palette, "The palette should be realized.");
                if (palette == null)
                {
                    return;
                }
                Verify.AreEqual(0, palette.SelectedIndex, "The palette should start on the pen's colour.");
                Verify.IsNull(withoutPreview.FindVisualChildByName("StrokePreviewCanvas"), "The template has no preview.");

                palette.SelectedIndex = 2;
                Verify.AreEqual(2, otherPen.SelectedBrushIndex, "Selecting a colour should update the pen's index.");
                Verify.AreEqual(ColorOf(brushes[2]), ColorOf(otherPen.SelectedBrush), "Selecting a colour should update the pen's brush.");
                Verify.IsNull(withoutPreview.FindVisualChildByName("StrokePreviewCanvas"), "A selection should not create a preview.");
                Content = null;
            });
        }

        // In the stock template a palette selection and a size change both reach the pen and repaint the sample
        // stroke in the new colour and width; the pen's width also flows back to the slider, clamped to its range.
        [TestMethod]
        public void PenConfigurationPaletteAndSliderUpdatePenAndPreview()
        {
            RunOnUIThread.Execute(() =>
            {
                var brushes = CreateBrushes(4);
                var pen = new InkToolbarBallpointPenButton { Palette = brushes, SelectedBrushIndex = 0 };
                var configuration = new InkToolbarPenConfigurationControl();
                configuration.SetValue(InkToolbarPenConfigurationControl.PenButtonProperty, pen);
                ShowConfiguration(configuration, pen);

                var palette = configuration.FindVisualChildByName("PenColorPalette") as ListViewBase;
                var slider = configuration.FindVisualChildByName("PenStrokeWidthSlider") as RangeBase;
                var canvas = configuration.FindVisualChildByName("StrokePreviewCanvas") as Canvas;
                Verify.IsNotNull(palette, "The palette should be realized.");
                Verify.IsNotNull(slider, "The size slider should be realized.");
                Verify.IsNotNull(canvas, "The preview canvas should be realized.");
                if (palette == null || slider == null || canvas == null)
                {
                    return;
                }
                var stroke = canvas.Children.FirstOrDefault() as XamlPath;
                Verify.IsNotNull(stroke, "The preview should hold a sample stroke.");
                if (stroke == null)
                {
                    return;
                }

                double min = pen.MinStrokeWidth;
                double max = pen.MaxStrokeWidth;
                Log.Comment(Inv("Pen width range [{0}, {1}], initial width {2}.", min, max, pen.SelectedStrokeWidth));
                Verify.IsLessThan(min, max, "The pen should have a non-empty width range.");
                Verify.AreEqual(min, slider.Minimum, "The slider minimum should follow the pen.");
                Verify.AreEqual(max, slider.Maximum, "The slider maximum should follow the pen.");
                Verify.AreEqual(pen.SelectedStrokeWidth, slider.Value, "The slider should start at the pen's width.");
                Verify.AreEqual(ColorOf(brushes[0]), ColorOf(stroke.Stroke), "The sample stroke should start in the pen's colour.");
                Verify.AreEqual(pen.SelectedStrokeWidth, stroke.StrokeThickness, "The sample stroke should start at the pen's width.");
                Verify.AreEqual(1.0, stroke.Opacity, "A ballpoint sample stroke should be opaque.");

                double widthBefore = stroke.StrokeThickness;
                palette.SelectedIndex = 3;
                Verify.AreEqual(3, pen.SelectedBrushIndex, "Selecting a colour should update the pen's index.");
                Verify.AreEqual(ColorOf(brushes[3]), ColorOf(pen.SelectedBrush), "Selecting a colour should update the pen's brush.");
                Verify.AreEqual(ColorOf(brushes[3]), ColorOf(stroke.Stroke), "Selecting a colour should repaint the sample stroke.");
                Verify.AreEqual(widthBefore, stroke.StrokeThickness, "A colour change should keep the sample width.");

                double sliderWidth = DistinctWidth(min, max, pen.SelectedStrokeWidth);
                slider.Value = sliderWidth;
                Verify.AreEqual(sliderWidth, pen.SelectedStrokeWidth, "Moving the slider should update the pen's width.");
                Verify.AreEqual(sliderWidth, stroke.StrokeThickness, "Moving the slider should resize the sample stroke.");
                Verify.AreEqual(ColorOf(brushes[3]), ColorOf(stroke.Stroke), "A width change should keep the sample colour.");

                double penWidth = DistinctWidth(min, max, sliderWidth);
                pen.SelectedStrokeWidth = penWidth;
                Verify.AreEqual(penWidth, slider.Value, "The slider should follow the pen's width.");
                Verify.AreEqual(penWidth, stroke.StrokeThickness, "The sample stroke should follow the pen's width.");

                slider.Value = max + 50;
                Verify.AreEqual(max, slider.Value, "The slider should clamp to the pen's maximum.");
                Verify.AreEqual(max, pen.SelectedStrokeWidth, "The pen should receive the clamped width.");
                Verify.AreEqual(max, stroke.StrokeThickness, "The sample stroke should use the clamped width.");
                Content = null;
            });
        }

        // ------------------------------------------------------------------------------------------
        // Palettes
        // ------------------------------------------------------------------------------------------

        // A palette that the palette list cannot bind to directly (a native BrushCollection exposes only
        // IVector<Brush>) is shown as a copy: same colours in order, the pen's selection, and later changes to
        // the original collection are not shown. An out-of-range pen index leaves the list unselected.
        [TestMethod]
        public void PenConfigurationCopiesNonBindablePalette()
        {
            RunOnUIThread.Execute(() =>
            {
                var brushes = new BrushCollection();
                foreach (var brush in CreateBrushes(4))
                {
                    brushes.Add(brush);
                }
                Verify.IsFalse(IsNativelyBindable(brushes),
                    "Precondition: a BrushCollection should expose neither IIterable<IInspectable> nor IBindableIterable.");

                var pen = new InkToolbarBallpointPenButton { Palette = brushes, SelectedBrushIndex = 2 };
                var configuration = new InkToolbarPenConfigurationControl();
                configuration.SetValue(InkToolbarPenConfigurationControl.PenButtonProperty, pen);
                ShowConfiguration(configuration, pen);

                var palette = configuration.FindVisualChildByName("PenColorPalette") as ListViewBase;
                Verify.IsNotNull(palette, "The palette should be realized.");
                if (palette == null)
                {
                    return;
                }
                Verify.IsNotNull(palette.ItemsSource, "The palette should have an items source.");
                Verify.IsFalse(ReferenceEquals(brushes, palette.ItemsSource), "A non-bindable palette should be shown as a copy.");
                Verify.AreEqual(4, palette.Items.Count, "The copy should hold every colour.");
                for (int i = 0; i < brushes.Count && i < palette.Items.Count; i++)
                {
                    Verify.AreEqual(ColorOf(brushes[i]), ColorOf(palette.Items[i] as Brush), Inv("Copied colour {0} should keep its order.", i));
                }
                Verify.AreEqual(2, palette.SelectedIndex, "The copy should select the pen's colour.");
                Verify.AreEqual(2, pen.SelectedBrushIndex, "Showing the copy should keep the pen's index.");
                Verify.AreEqual(ColorOf(brushes[2]), ColorOf(pen.SelectedBrush), "Showing the copy should keep the pen's brush.");

                brushes.Add(new SolidColorBrush(Colors.Gold));
                VerifyColors(brushes.Take(4).Select(ColorOf).ToList(), palette, "A colour added to the original collection should not appear in the copy");

                var outOfRange = new BrushCollection();
                foreach (var brush in CreateBrushes(2))
                {
                    outOfRange.Add(brush);
                }
                var otherPen = new InkToolbarBallpointPenButton { Palette = outOfRange, SelectedBrushIndex = 5 };
                var otherConfiguration = new InkToolbarPenConfigurationControl();
                otherConfiguration.SetValue(InkToolbarPenConfigurationControl.PenButtonProperty, otherPen);
                ShowConfiguration(otherConfiguration, otherPen);

                var otherPalette = otherConfiguration.FindVisualChildByName("PenColorPalette") as ListViewBase;
                Verify.IsNotNull(otherPalette, "The second palette should be realized.");
                if (otherPalette == null)
                {
                    return;
                }
                VerifyColors(outOfRange.Select(ColorOf).ToList(), otherPalette, "The second copy should hold both colours in order");
                Verify.AreEqual(-1, otherPalette.SelectedIndex, "An out-of-range pen index should leave the palette unselected.");
                Verify.AreEqual(5, otherPen.SelectedBrushIndex, "Showing the palette should not rewrite an out-of-range pen index.");
                Content = null;
            });
        }

        // An observable palette is shown directly, so colours inserted or removed before the selected one while it
        // is shown move the selection; the pen's index follows so it keeps the same colour. After the pen button is
        // cleared, palette changes no longer touch the former pen.
        [TestMethod]
        public void PenConfigurationTracksObservablePaletteEdits()
        {
            RunOnUIThread.Execute(() =>
            {
                var brushes = new ObservableCollection<Brush>(CreateBrushes(4));
                var pen = new InkToolbarBallpointPenButton { Palette = brushes, SelectedBrushIndex = 2 };
                var configuration = new InkToolbarPenConfigurationControl();
                configuration.SetValue(InkToolbarPenConfigurationControl.PenButtonProperty, pen);
                ShowConfiguration(configuration, pen);

                var palette = configuration.FindVisualChildByName("PenColorPalette") as ListViewBase;
                Verify.IsNotNull(palette, "The palette should be realized.");
                if (palette == null)
                {
                    return;
                }
                Verify.AreEqual(2, palette.SelectedIndex, "The palette should start on the pen's colour.");
                var selected = ColorOf(brushes[2]);

                brushes.Insert(0, new SolidColorBrush(Colors.Gold));
                VerifyColors(brushes.Select(ColorOf).ToList(), palette, "An inserted colour should be shown in place");
                Verify.AreEqual(3, palette.SelectedIndex, "Inserting before the selection should move it.");
                Verify.AreEqual(3, pen.SelectedBrushIndex, "The pen's index should follow the moved selection.");
                Verify.AreEqual(selected, ColorOf(pen.SelectedBrush), "The pen should keep the same colour after an insert.");

                brushes.RemoveAt(0);
                Verify.AreEqual(2, palette.SelectedIndex, "Removing before the selection should move it back.");
                Verify.AreEqual(2, pen.SelectedBrushIndex, "The pen's index should follow the selection after a removal.");
                Verify.AreEqual(selected, ColorOf(pen.SelectedBrush), "The pen should keep the same colour after a removal.");

                brushes.Add(new SolidColorBrush(Colors.Silver));
                VerifyColors(brushes.Select(ColorOf).ToList(), palette, "An appended colour should be shown at the end");
                Verify.AreEqual(2, palette.SelectedIndex, "Appending after the selection should not move it.");
                Verify.AreEqual(2, pen.SelectedBrushIndex, "Appending after the selection should keep the pen's index.");

                // Removing the selected colour itself: observed only (see PCC-1 in the discovery report).
                brushes.RemoveAt(2);
                Log.Comment(Inv("After removing the selected colour: palette SelectedIndex={0}, pen SelectedBrushIndex={1}.",
                    palette.SelectedIndex, pen.SelectedBrushIndex));

                // A removal before the selected colour can move the selection to the first entry; index 0 is a valid
                // selection that the pen must follow too.
                palette.SelectedIndex = 1;
                Verify.AreEqual(1, pen.SelectedBrushIndex, "Selecting the second colour should update the pen.");
                var secondColor = ColorOf(brushes[1]);
                Verify.AreEqual(secondColor, ColorOf(pen.SelectedBrush), "Selecting the second colour should update the pen's brush.");
                brushes.RemoveAt(0);
                VerifyColors(brushes.Select(ColorOf).ToList(), palette, "Removing the first colour should drop it from the palette");
                Verify.AreEqual(0, palette.SelectedIndex, "Removing the colour before the selection should move it to the first entry.");
                Verify.AreEqual(0, pen.SelectedBrushIndex, "The pen's index should follow the selection to the first entry.");
                Verify.AreEqual(secondColor, ColorOf(pen.SelectedBrush), "The pen should keep the same colour when its selection moves to the first entry.");

                palette.SelectedIndex = 0;
                Verify.AreEqual(0, pen.SelectedBrushIndex, "Selecting the first colour should keep the pen on it.");

                configuration.SetValue(InkToolbarPenConfigurationControl.PenButtonProperty, null);
                brushes.Insert(0, new SolidColorBrush(Colors.Teal));
                Verify.AreEqual(1, palette.SelectedIndex, "The palette selection should still move with the insert.");
                Verify.AreEqual(0, pen.SelectedBrushIndex, "A pen that is no longer bound should not be updated.");
                Content = null;
            });
        }

        // The control may be given a new template without preview parts while the app still holds the previous
        // sample stroke; a later palette selection must still update the pen without error.
        [TestMethod]
        public void PenConfigurationReTemplateWithoutPreviewKeepsHeldStrokeDetached()
        {
            const string noPreview =
                "<Grid x:Name='RootElement'>" +
                "<GridView x:Name='PenColorPalette' />" +
                "</Grid>";

            RunOnUIThread.Execute(() =>
            {
                var brushes = CreateBrushes(3);
                var pen = new InkToolbarBallpointPenButton { Palette = brushes, SelectedBrushIndex = 0 };
                var configuration = new InkToolbarPenConfigurationControl();
                configuration.SetValue(InkToolbarPenConfigurationControl.PenButtonProperty, pen);
                ShowConfiguration(configuration, pen);

                var heldStroke = PreviewStroke(configuration);
                Verify.IsNotNull(heldStroke, "The stock template should create a sample stroke.");
                if (heldStroke == null)
                {
                    return;
                }

                configuration.Template = LoadTemplate(noPreview);
                configuration.ApplyTemplate();
                configuration.UpdateLayout();

                Verify.IsNull(configuration.FindVisualChildByName("StrokePreviewCanvas"), "The new template has no preview.");
                Verify.IsFalse(IsDescendantOf(heldStroke, configuration), "The held sample stroke should no longer be part of the control.");
                var palette = configuration.FindVisualChildByName("PenColorPalette") as ListViewBase;
                Verify.IsNotNull(palette, "The new template's palette should be realized.");
                if (palette == null)
                {
                    return;
                }
                VerifyColors(brushes.Select(ColorOf).ToList(), palette, "The new palette should list the pen's colours in order");

                palette.SelectedIndex = 1;
                Verify.AreEqual(1, pen.SelectedBrushIndex, "A selection in the new palette should update the pen.");
                Verify.AreEqual(ColorOf(brushes[1]), ColorOf(pen.SelectedBrush), "A selection in the new palette should update the pen's brush.");
                Log.Comment(Inv("Held sample stroke after the re-template: stroke colour {0}, thickness {1}.",
                    ColorOf(heldStroke.Stroke)?.ToString() ?? "none", heldStroke.StrokeThickness));
                Content = null;
            });
        }

        // ------------------------------------------------------------------------------------------
        // High contrast
        // ------------------------------------------------------------------------------------------

        // In high contrast the pen flyout shows outlined swatches and filters its palette by the target presenter's
        // HighContrastAdjustment (all colours / only the system ink colour / the colours with at least 7:1 contrast,
        // each followed by the system ink colour when missing), and paints the sample stroke in the selected swatch's
        // colour. A configuration without a toolbar uses the default UseSystemColorsWhenNecessary rule.
        [TestMethod]
        public void PenConfigurationInHighContrastUsesOutlinedSwatchesAndSwatchPreview()
        {
            InkToolbar toolbar = null;
            InkCanvas canvas = null;
            InkToolbarPenButton pen = null;
            Flyout flyout = null;
            IExpandCollapseProvider expandCollapse = null;
            InkToolbarPenConfigurationControl probe = null;
            DataTemplate probeTemplateBefore = null;

            LoadToolbar(true, null, out toolbar, out canvas);
            if (toolbar == null || canvas == null)
            {
                return;
            }
            RunOnUIThread.Execute(() =>
            {
                pen = toolbar.GetToolButton(InkToolbarTool.BallpointPen) as InkToolbarPenButton;
                Verify.IsNotNull(pen, "The default toolbar should have a ballpoint pen.");
                if (pen == null)
                {
                    return;
                }
                flyout = FlyoutBase.GetAttachedFlyout(pen) as Flyout;
                expandCollapse = FrameworkElementAutomationPeer.CreatePeerForElement(pen)?.GetPattern(PatternInterface.ExpandCollapse) as IExpandCollapseProvider;
                Verify.IsNotNull(flyout, "The pen should have a configuration flyout.");
                Verify.IsNotNull(expandCollapse, "The pen should expose ExpandCollapse.");

                // Colours on both sides of the 7:1 threshold so the three adjustments give different palettes.
                pen.Palette = CreateHighContrastBrushes();
                pen.SelectedBrushIndex = 0;

                // Probe: a configuration that is already shown when high contrast turns on (log only).
                var probePen = new InkToolbarBallpointPenButton { Palette = CreateBrushes(3) };
                probe = new InkToolbarPenConfigurationControl();
                probe.SetValue(InkToolbarPenConfigurationControl.PenButtonProperty, probePen);
                var root = (StackPanel)Content;
                root.Children.Add(probePen);
                root.Children.Add(probe);
                root.UpdateLayout();
                probeTemplateBefore = (probe.FindVisualChildByName("PenColorPalette") as ListViewBase)?.ItemTemplate;
            });
            if (pen == null || flyout == null || expandCollapse == null)
            {
                return;
            }

            bool initialHighContrast = new AccessibilitySettings().HighContrast;
            Log.Comment(Inv("OS high contrast before the test: {0}.", initialHighContrast));
            bool changed = false;
            try
            {
                if (!initialHighContrast)
                {
                    bool set = HighContrastSwitch.TrySet(true, out int error);
                    Verify.IsTrue(set, Inv("SPI_SETHIGHCONTRAST (on) should succeed (error {0}).", error));
                    changed = set;
                    bool on = set && HighContrastSwitch.WaitForState(true, TimeSpan.FromSeconds(60));
                    Verify.IsTrue(on, "AccessibilitySettings.HighContrast should report high contrast within 60 seconds.");
                    if (!on)
                    {
                        return;
                    }
                }
                IdleSynchronizer.Wait();

                RunOnUIThread.Execute(() =>
                {
                    var probePalette = probe.FindVisualChildByName("PenColorPalette") as ListViewBase;
                    Log.Comment(Inv("Probe: an already-shown palette {0} its item template when high contrast turned on.",
                        (probePalette != null && probePalette.ItemTemplate != probeTemplateBefore) ? "changed" : "kept"));
                    canvas.InkPresenter.HighContrastAdjustment = InkHighContrastAdjustment.UseSystemColors;
                });

                if (!ShowFlyout(expandCollapse, flyout, "The pen flyout (UseSystemColors)"))
                {
                    return;
                }
                RunOnUIThread.Execute(() =>
                {
                    var configuration = flyout.Content as InkToolbarPenConfigurationControl;
                    var palette = configuration?.FindVisualChildByName("PenColorPalette") as ListViewBase;
                    var stroke = configuration == null ? null : PreviewStroke(configuration);
                    Verify.IsNotNull(palette, "The pen flyout should show a palette.");
                    Verify.IsNotNull(stroke, "The pen flyout should show a sample stroke.");
                    if (palette == null || stroke == null)
                    {
                        return;
                    }
                    VerifyHighContrastItemTemplate(palette, "The pen flyout in high contrast");
                    var systemInk = new UISettings().UIElementColor(UIElementType.WindowText);
                    VerifyColors(new List<WinColor?> { systemInk }, palette, "UseSystemColors should offer only the system ink (WindowText) colour");

                    // The first sample stroke is painted while the template is applied, before the control has read the
                    // high-contrast state; a width change repaints it through the high-contrast path.
                    pen.SelectedStrokeWidth = 3;
                    Verify.AreEqual(3.0, stroke.StrokeThickness, "A width change in high contrast should resize the sample stroke.");
                    Verify.AreEqual(ColorOf(pen.SelectedBrush), ColorOf(stroke.Stroke), "In high contrast the sample stroke should use the pen's selected swatch colour.");
                });
                if (!HideFlyout(expandCollapse, flyout, "The pen flyout (UseSystemColors)"))
                {
                    return;
                }

                RunOnUIThread.Execute(() => canvas.InkPresenter.HighContrastAdjustment = InkHighContrastAdjustment.UseOriginalColors);
                if (!ShowFlyout(expandCollapse, flyout, "The pen flyout (UseOriginalColors)"))
                {
                    return;
                }
                RunOnUIThread.Execute(() =>
                {
                    var configuration = flyout.Content as InkToolbarPenConfigurationControl;
                    var palette = configuration?.FindVisualChildByName("PenColorPalette") as ListViewBase;
                    Verify.IsNotNull(palette, "The pen flyout should show a palette.");
                    if (palette == null || pen.Palette == null)
                    {
                        return;
                    }
                    var systemInk = new UISettings().UIElementColor(UIElementType.WindowText);
                    var original = pen.Palette.Select(b => ColorOf(b)).ToList();
                    VerifyColors(ExpectedHighContrastColors(original, InkHighContrastAdjustment.UseOriginalColors, systemInk, SystemBackground()), palette,
                        "UseOriginalColors should keep every colour in order, then the system ink colour if it is missing");
                    VerifyHighContrastItemTemplate(palette, "The reopened pen flyout in high contrast");
                });
                if (!HideFlyout(expandCollapse, flyout, "The pen flyout (UseOriginalColors)"))
                {
                    return;
                }

                RunOnUIThread.Execute(() => canvas.InkPresenter.HighContrastAdjustment = InkHighContrastAdjustment.UseSystemColorsWhenNecessary);
                if (!ShowFlyout(expandCollapse, flyout, "The pen flyout (UseSystemColorsWhenNecessary)"))
                {
                    return;
                }
                RunOnUIThread.Execute(() =>
                {
                    var configuration = flyout.Content as InkToolbarPenConfigurationControl;
                    var palette = configuration?.FindVisualChildByName("PenColorPalette") as ListViewBase;
                    Verify.IsNotNull(palette, "The pen flyout should show a palette.");
                    if (palette == null || pen.Palette == null)
                    {
                        return;
                    }
                    var systemInk = new UISettings().UIElementColor(UIElementType.WindowText);
                    var original = pen.Palette.Select(b => ColorOf(b)).ToList();
                    var expected = ExpectedHighContrastColors(original, InkHighContrastAdjustment.UseSystemColorsWhenNecessary, systemInk, SystemBackground());
                    VerifyDistinguishesAdjustments(original, expected, systemInk, SystemBackground());
                    VerifyColors(expected, palette, "UseSystemColorsWhenNecessary should keep the colours with at least 7:1 contrast against the background, then the system ink colour if it is missing");

                    // The flyout previews its own pen even when the app makes another pen the active tool, so in high
                    // contrast the sample stroke follows the configured pen's swatch, not the toolbar's drawing attributes.
                    var pencil = toolbar.GetToolButton(InkToolbarTool.Pencil) as InkToolbarPenButton;
                    var stroke = PreviewStroke(configuration);
                    Verify.IsNotNull(pencil, "The default toolbar should have a pencil.");
                    Verify.IsNotNull(stroke, "The pen flyout should show a sample stroke.");
                    if (pencil == null || stroke == null || expected.Count < 2)
                    {
                        return;
                    }
                    toolbar.ActiveTool = pencil;
                    var pencilAttributes = toolbar.InkDrawingAttributes;
                    Verify.IsNotNull(pencilAttributes, "The pencil should provide the toolbar's drawing attributes.");
                    if (pencilAttributes == null)
                    {
                        return;
                    }
                    Log.Comment(Inv("Active pencil attributes: colour {0}, width {1}; configured pen width {2}.",
                        FormatColor(pencilAttributes.Color), pencilAttributes.Size.Width, pen.SelectedStrokeWidth));
                    Verify.AreNotEqual((double)pencilAttributes.Size.Width, pen.SelectedStrokeWidth,
                        "Precondition: the active pencil's width should differ from the configured pen's width.");

                    palette.SelectedIndex = 1;
                    Verify.AreEqual(1, pen.SelectedBrushIndex, "Selecting a swatch should update the configured pen even when it is not the active tool.");
                    Verify.AreEqual(expected[1], ColorOf(pen.SelectedBrush), "The configured pen should take the selected high-contrast swatch.");
                    Verify.AreEqual(ColorOf(pen.SelectedBrush), ColorOf(stroke.Stroke), "The sample stroke should show the configured pen's swatch, not the active pencil's colour.");
                    Verify.AreEqual(pen.SelectedStrokeWidth, stroke.StrokeThickness, "The sample stroke should show the configured pen's width, not the active pencil's width.");
                    Verify.AreEqual((double)pencilAttributes.Size.Width, (double)toolbar.InkDrawingAttributes.Size.Width,
                        "Selecting a swatch for a pen that is not active should leave the toolbar's drawing attributes unchanged.");
                    toolbar.ActiveTool = pen;
                });
                if (!HideFlyout(expandCollapse, flyout, "The pen flyout (UseSystemColorsWhenNecessary)"))
                {
                    return;
                }

                RunOnUIThread.Execute(() =>
                {
                    var brushes = CreateHighContrastBrushes();
                    var standalonePen = new InkToolbarBallpointPenButton { Palette = brushes, SelectedBrushIndex = 0 };
                    var configuration = new InkToolbarPenConfigurationControl();
                    configuration.SetValue(InkToolbarPenConfigurationControl.PenButtonProperty, standalonePen);
                    var root = (StackPanel)Content;
                    root.Children.Add(standalonePen);
                    root.Children.Add(configuration);
                    root.UpdateLayout();

                    var palette = configuration.FindVisualChildByName("PenColorPalette") as ListViewBase;
                    Verify.IsNotNull(palette, "The stand-alone palette should be realized.");
                    if (palette == null)
                    {
                        return;
                    }
                    VerifyHighContrastItemTemplate(palette, "A stand-alone configuration in high contrast");
                    // Without a toolbar there is no presenter, so the default adjustment (UseSystemColorsWhenNecessary) applies.
                    var systemInk = new UISettings().UIElementColor(UIElementType.WindowText);
                    var original = brushes.Select(b => ColorOf(b)).ToList();
                    var expected = ExpectedHighContrastColors(original, InkHighContrastAdjustment.UseSystemColorsWhenNecessary, systemInk, SystemBackground());
                    VerifyDistinguishesAdjustments(original, expected, systemInk, SystemBackground());
                    VerifyColors(expected, palette, "A stand-alone configuration should filter with the default UseSystemColorsWhenNecessary rule");

                    // Without a toolbar the high-contrast branch is the only source of the repainted sample stroke: select a
                    // non-default swatch and change the width, then compare with the pen's own selection (not WindowText).
                    var stroke = PreviewStroke(configuration);
                    Verify.IsNotNull(stroke, "The stand-alone configuration should show a sample stroke.");
                    if (stroke == null || expected.Count < 2)
                    {
                        return;
                    }
                    Log.Comment(Inv("High contrast while the stand-alone preview is repainted: {0}.", new AccessibilitySettings().HighContrast));
                    Verify.AreNotEqual(standalonePen.MaxStrokeWidth, standalonePen.SelectedStrokeWidth,
                        "Precondition: the pen's width should differ from its maximum width.");
                    palette.SelectedIndex = 1;
                    Verify.AreEqual(1, standalonePen.SelectedBrushIndex, "Selecting a swatch should update the stand-alone pen.");
                    Verify.AreEqual(expected[1], ColorOf(standalonePen.SelectedBrush), "The stand-alone pen should take the selected high-contrast swatch.");
                    Verify.AreEqual(ColorOf(standalonePen.SelectedBrush), ColorOf(stroke.Stroke), "The sample stroke should be repainted in the selected swatch's colour.");
                    Verify.AreEqual(standalonePen.SelectedStrokeWidth, stroke.StrokeThickness, "The sample stroke should keep the pen's width.");

                    standalonePen.SelectedStrokeWidth = 5;
                    Verify.AreEqual(5.0, stroke.StrokeThickness, "A width change in high contrast should resize the sample stroke.");
                    Verify.AreEqual(ColorOf(standalonePen.SelectedBrush), ColorOf(stroke.Stroke), "A width change should keep the selected swatch's colour.");
                });
            }
            finally
            {
                if (changed)
                {
                    bool reset = HighContrastSwitch.TrySet(false, out int error);
                    bool off = reset && HighContrastSwitch.WaitForState(false, TimeSpan.FromSeconds(60));
                    Verify.IsTrue(off, Inv("The OS high contrast setting should be restored to off (set={0}, error {1}).", reset, error));
                }
                Log.Comment(Inv("OS high contrast after the test: {0} (initially {1}).", new AccessibilitySettings().HighContrast, initialHighContrast));
                RunOnUIThread.Execute(() =>
                {
                    if (flyout != null && flyout.IsOpen)
                    {
                        flyout.Hide();
                    }
                });
                IdleSynchronizer.Wait();
            }

            if (initialHighContrast)
            {
                return;
            }

            // Positive control once high contrast is off again: a new configuration keeps the normal swatches.
            RunOnUIThread.Execute(() =>
            {
                var controlPen = new InkToolbarBallpointPenButton { Palette = CreateBrushes(2) };
                var configuration = new InkToolbarPenConfigurationControl();
                configuration.SetValue(InkToolbarPenConfigurationControl.PenButtonProperty, controlPen);
                ShowConfiguration(configuration, controlPen);
                var palette = configuration.FindVisualChildByName("PenColorPalette") as ListViewBase;
                Verify.IsNotNull(palette, "The control palette should be realized.");
                if (palette == null)
                {
                    return;
                }
                var highContrastTemplate = palette.Resources.TryGetValue(HighContrastItemTemplateKey, out object value) ? value as DataTemplate : null;
                Verify.IsNotNull(highContrastTemplate, "The stock palette should define the high-contrast item template.");
                Verify.IsNotNull(palette.ItemTemplate, "Without high contrast the palette should keep its normal item template.");
                Verify.AreNotEqual(highContrastTemplate, palette.ItemTemplate, "Without high contrast the palette should not use the outlined swatches.");
                Content = null;
            });
        }

        // ------------------------------------------------------------------------------------------
        // App-supplied configuration for a custom pen
        // ------------------------------------------------------------------------------------------

        // A custom pen can supply an InkToolbarPenConfigurationControl as its configuration content. The toolbar
        // binds it to the custom pen and, on open, moves focus to the selected swatch; an app template without a
        // palette still opens and stays bound.
        [TestMethod]
        public void CustomPenConfigurationContentIsBoundAndFocusedOnOpen()
        {
            const string noPalette =
                "<Grid x:Name='RootElement'>" +
                "<TextBlock x:Name='PenStrokeWidthTitle' Text='Unlocalized size' />" +
                "<Slider x:Name='PenStrokeWidthSlider' />" +
                "</Grid>";

            InkToolbarCustomPenButton stockPen = null;
            InkToolbarCustomPenButton retemplatedPen = null;
            InkToolbarPenConfigurationControl stockConfiguration = null;
            InkToolbarPenConfigurationControl retemplatedConfiguration = null;

            LoadToolbar(true, toolbar =>
            {
                stockConfiguration = new InkToolbarPenConfigurationControl();
                stockPen = new InkToolbarCustomPenButton { CustomPen = new PenConfigurationCustomPen(), ConfigurationContent = stockConfiguration };
                retemplatedConfiguration = new InkToolbarPenConfigurationControl { Template = LoadTemplate(noPalette) };
                retemplatedPen = new InkToolbarCustomPenButton { CustomPen = new PenConfigurationCustomPen(), ConfigurationContent = retemplatedConfiguration };
                toolbar.Children.Add(stockPen);
                toolbar.Children.Add(retemplatedPen);
            }, out InkToolbar loadedToolbar, out InkCanvas _);
            if (loadedToolbar == null)
            {
                return;
            }

            Flyout stockFlyout = null;
            Flyout retemplatedFlyout = null;
            IExpandCollapseProvider stockExpand = null;
            IExpandCollapseProvider retemplatedExpand = null;
            RunOnUIThread.Execute(() =>
            {
                stockFlyout = FlyoutBase.GetAttachedFlyout(stockPen) as Flyout;
                retemplatedFlyout = FlyoutBase.GetAttachedFlyout(retemplatedPen) as Flyout;
                stockExpand = FrameworkElementAutomationPeer.CreatePeerForElement(stockPen)?.GetPattern(PatternInterface.ExpandCollapse) as IExpandCollapseProvider;
                retemplatedExpand = FrameworkElementAutomationPeer.CreatePeerForElement(retemplatedPen)?.GetPattern(PatternInterface.ExpandCollapse) as IExpandCollapseProvider;
                Verify.IsNotNull(stockFlyout, "The first custom pen should have a flyout.");
                Verify.IsNotNull(retemplatedFlyout, "The second custom pen should have a flyout.");
                Verify.IsNotNull(stockExpand, "A custom pen with configuration content should expose ExpandCollapse.");
                Verify.IsNotNull(retemplatedExpand, "A custom pen with configuration content should expose ExpandCollapse.");
            });
            if (stockFlyout == null || retemplatedFlyout == null || stockExpand == null || retemplatedExpand == null)
            {
                return;
            }

            try
            {
                if (!ShowFlyout(stockExpand, stockFlyout, "The custom pen flyout"))
                {
                    return;
                }
                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(stockConfiguration, stockFlyout.Content, "The flyout should show the app's configuration control.");
                    Verify.AreEqual(stockPen, stockConfiguration.PenButton, "The toolbar should bind the configuration to the custom pen.");
                    Verify.AreEqual(stockPen, loadedToolbar.ActiveTool, "Opening the custom pen's flyout should select it.");
                    var palette = stockConfiguration.FindVisualChildByName("PenColorPalette") as ListViewBase;
                    Verify.IsNotNull(palette, "The stock template should show a palette.");
                    if (palette == null || stockPen.Palette == null)
                    {
                        return;
                    }
                    VerifyColors(stockPen.Palette.Select(ColorOf).ToList(), palette, "The palette should list the custom pen's colours in order");
                    Verify.AreEqual(stockPen.SelectedBrushIndex, palette.SelectedIndex, "The palette should select the custom pen's colour.");
                    var expectedFocus = palette.ContainerFromIndex(stockPen.SelectedBrushIndex);
                    var focused = FocusManager.GetFocusedElement(stockConfiguration.XamlRoot);
                    Verify.IsNotNull(expectedFocus, "The selected swatch should be realized when the flyout opens.");
                    Verify.AreEqual(expectedFocus, focused, "Opening the flyout should move focus to the selected swatch.");
                });
                if (!HideFlyout(stockExpand, stockFlyout, "The custom pen flyout"))
                {
                    return;
                }

                if (!ShowFlyout(retemplatedExpand, retemplatedFlyout, "The re-templated custom pen flyout"))
                {
                    return;
                }
                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(retemplatedConfiguration, retemplatedFlyout.Content, "The flyout should show the re-templated control.");
                    Verify.AreEqual(retemplatedPen, retemplatedConfiguration.PenButton, "The re-templated control should be bound to its custom pen.");
                    Verify.IsNull(retemplatedConfiguration.FindVisualChildByType<ListViewBase>(), "The re-templated control has no palette.");
                    var sizeTitle = retemplatedConfiguration.FindVisualChildByName("PenStrokeWidthTitle") as TextBlock;
                    Verify.IsNotNull(sizeTitle, "The re-templated size heading should be realized.");
                    if (sizeTitle != null)
                    {
                        Verify.AreEqual("Size", sizeTitle.Text, "The re-templated size heading should be localized.");
                    }
                    Verify.IsFalse(FocusManager.GetFocusedElement(retemplatedConfiguration.XamlRoot) is SelectorItem,
                        "Without a palette no swatch can take focus on open.");
                });
                HideFlyout(retemplatedExpand, retemplatedFlyout, "The re-templated custom pen flyout");
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    if (stockFlyout.IsOpen)
                    {
                        stockFlyout.Hide();
                    }
                    if (retemplatedFlyout.IsOpen)
                    {
                        retemplatedFlyout.Hide();
                    }
                });
                IdleSynchronizer.Wait();
                RunOnUIThread.Execute(() => Content = null);
            }
        }

        // ------------------------------------------------------------------------------------------
        // Tool buttons, flyout style, stencil event, size-slider peer
        // ------------------------------------------------------------------------------------------

        // When the app shadows DefaultFlyoutPresenterStyle with something that is not a Style, tool and menu buttons
        // build their flyout presenter style from the acrylic fallback resources instead of basing it on the
        // default style. With the key restored they base it on the default style again.
        [TestMethod]
        public void ToolFlyoutFallsBackToAcrylicPresenterStyle()
        {
            const string defaultStyleKey = "DefaultFlyoutPresenterStyle";
            const string backgroundKey = "AcrylicBackgroundFillColorDefaultBrush";
            const string borderKey = "SurfaceStrokeColorDefaultBrush";
            const string cornerKey = "ControlCornerRadius";
            var keys = new[] { defaultStyleKey, backgroundKey, borderKey, cornerKey };

            RunOnUIThread.Execute(() =>
            {
                var resources = Application.Current.Resources;
                var saved = new Dictionary<string, object>();
                foreach (var entry in resources)
                {
                    if (entry.Key is string key && keys.Contains(key))
                    {
                        saved[key] = entry.Value;
                    }
                }
                Log.Comment(Inv("Application resources defined locally before the test: [{0}].", string.Join(", ", saved.Keys)));

                try
                {
                    var background = new SolidColorBrush(Colors.Orange);
                    var border = new SolidColorBrush(Colors.Purple);
                    var corner = new CornerRadius(7);
                    resources[defaultStyleKey] = "not a style";
                    resources[backgroundKey] = background;
                    resources[borderKey] = border;
                    resources[cornerKey] = corner;

                    VerifyFallbackPresenterStyle(new InkToolbarBallpointPenButton(), background, border, corner, "A tool button");
                    VerifyFallbackPresenterStyle(new InkToolbarStencilButton(), background, border, corner, "A menu button");

                    // Only the default style shadowed: the fallback resources come from the app's merged dictionaries.
                    RestoreResources(resources, new[] { backgroundKey, borderKey, cornerKey }, saved);
                    var style = GetPresenterStyle(new InkToolbarPencilButton(), "A pencil button");
                    if (style != null)
                    {
                        Verify.IsNull(style.BasedOn, "Without a default presenter style the fallback should not be based on anything.");
                        VerifySetter(style, Control.BorderThicknessProperty, new Thickness(1), "The fallback border thickness");
                        VerifyOptionalSetter(style, Control.BackgroundProperty, TryLookup(resources, backgroundKey), "The fallback background");
                        VerifyOptionalSetter(style, Control.BorderBrushProperty, TryLookup(resources, borderKey), "The fallback border brush");
                        VerifyOptionalSetter(style, Control.CornerRadiusProperty, TryLookup(resources, cornerKey), "The fallback corner radius");
                    }
                }
                finally
                {
                    RestoreResources(resources, keys, saved);
                }

                foreach (var key in keys.Where(k => !saved.ContainsKey(k)))
                {
                    Verify.IsFalse(resources.Any(entry => Equals(entry.Key, key)), Inv("The temporary '{0}' entry should be removed.", key));
                }

                var defaultStyle = TryLookup(resources, defaultStyleKey) as Style;
                Verify.IsNotNull(defaultStyle, "DefaultFlyoutPresenterStyle should resolve to a Style again.");
                var restored = GetPresenterStyle(new InkToolbarHighlighterButton(), "A highlighter button");
                if (restored != null && defaultStyle != null)
                {
                    Verify.AreEqual(defaultStyle, restored.BasedOn, "With the default style available the presenter style should be based on it.");
                    Verify.IsNull(FindSetter(restored, Control.BorderThicknessProperty), "The default-based style should not add a border thickness.");
                    VerifySetter(restored, Control.PaddingProperty, new Thickness(0), "The default-based padding");
                }
            });
        }

        // A tool button that is not inside an InkToolbar opens and closes its own (empty) flyout through UI
        // Automation. Once its flyout is detached it reads as a leaf and Expand/Collapse do nothing.
        [TestMethod]
        public void StandaloneToolButtonPeerOpensClosesOwnFlyout()
        {
            InkToolbarBallpointPenButton button = null;
            Flyout flyout = null;
            AutomationPeer peer = null;
            IExpandCollapseProvider expandCollapse = null;
            RunOnUIThread.Execute(() =>
            {
                button = new InkToolbarBallpointPenButton();
                Content = button;
                Content.UpdateLayout();
                flyout = FlyoutBase.GetAttachedFlyout(button) as Flyout;
                peer = FrameworkElementAutomationPeer.CreatePeerForElement(button);
                expandCollapse = peer?.GetPattern(PatternInterface.ExpandCollapse) as IExpandCollapseProvider;
                Verify.IsNotNull(flyout, "A stand-alone pen button should still have a flyout.");
                Verify.IsNotNull(expandCollapse, "A stand-alone pen button should expose ExpandCollapse.");
            });
            if (flyout == null || expandCollapse == null)
            {
                return;
            }

            try
            {
                if (!ShowFlyout(expandCollapse, flyout, "The stand-alone pen flyout"))
                {
                    return;
                }
                RunOnUIThread.Execute(() =>
                {
                    Verify.IsTrue(flyout.IsOpen, "UIA Expand should open the stand-alone flyout.");
                    Verify.IsNull(flyout.Content, "Without a toolbar no pen configuration should be created.");
                    Log.Comment(Inv("Stand-alone ExpandCollapseState while open: {0}.", expandCollapse.ExpandCollapseState));
                });
                if (!HideFlyout(expandCollapse, flyout, "The stand-alone pen flyout"))
                {
                    return;
                }
                RunOnUIThread.Execute(() => Verify.IsFalse(flyout.IsOpen, "UIA Collapse should close the stand-alone flyout."));

                RunOnUIThread.Execute(() =>
                {
                    FlyoutBase.SetAttachedFlyout(button, null);
                    Verify.AreEqual(ExpandCollapseState.LeafNode, expandCollapse.ExpandCollapseState,
                        "Without an attached flyout the button should read as a leaf.");
                    Verify.IsNull(peer.GetPattern(PatternInterface.ExpandCollapse), "Without an attached flyout ExpandCollapse should not be offered.");
                    expandCollapse.Expand();
                    expandCollapse.Collapse();
                    Verify.IsFalse(flyout.IsOpen, "Expand without an attached flyout should not open the former flyout.");
                });
                IdleSynchronizer.Wait();
                RunOnUIThread.Execute(() =>
                {
                    Verify.IsFalse(VisualTreeHelper.GetOpenPopupsForXamlRoot(button.XamlRoot).Any(p => p.Child is FlyoutPresenter),
                        "No flyout should be open after Expand on a leaf button.");
                });
            }
            finally
            {
                RunOnUIThread.Execute(() =>
                {
                    if (flyout.IsOpen)
                    {
                        flyout.Hide();
                    }
                });
                IdleSynchronizer.Wait();
                RunOnUIThread.Execute(() => Content = null);
            }
        }

        // An out-of-range ButtonFlyoutPlacement puts the tool buttons in the bottom flyout-direction state, like
        // Auto/Bottom; a valid placement afterwards applies normally.
        [TestMethod]
        public void InvalidFlyoutPlacementFallsBackToBottomDirectionOnToolButton()
        {
            LoadToolbar(false, null, out InkToolbar toolbar, out InkCanvas _);
            if (toolbar == null)
            {
                return;
            }

            RunOnUIThread.Execute(() =>
            {
                var buttons = new[] { InkToolbarTool.BallpointPen, InkToolbarTool.Eraser }
                    .Select(tool => toolbar.GetToolButton(tool)).ToArray();
                var groups = buttons.Select(button => GetDirectionGroup(button)).ToArray();
                for (int i = 0; i < buttons.Length; i++)
                {
                    Verify.IsNotNull(groups[i], Inv("Tool button {0} should have ButtonFlyoutDirectionStates.", i));
                }
                if (groups.Any(g => g == null))
                {
                    return;
                }

                try
                {
                    toolbar.ButtonFlyoutPlacement = InkToolbarButtonFlyoutPlacement.Top;
                    VerifyDirection(groups, "TopDirection", "Top placement");

                    toolbar.ButtonFlyoutPlacement = (InkToolbarButtonFlyoutPlacement)99;
                    Verify.AreEqual(99, (int)toolbar.ButtonFlyoutPlacement, "The out-of-range placement should be stored.");
                    VerifyDirection(groups, "BottomDirection", "An out-of-range placement");

                    toolbar.ButtonFlyoutPlacement = InkToolbarButtonFlyoutPlacement.Right;
                    VerifyDirection(groups, "RightDirection", "Right placement after an out-of-range one");
                }
                finally
                {
                    toolbar.ButtonFlyoutPlacement = InkToolbarButtonFlyoutPlacement.Auto;
                    Content = null;
                }
            });
        }

        // IsStencilButtonCheckedChanged reports the toolbar's stencil button and the stencil kind it shows (or
        // last showed), once per change of IsStencilButtonChecked.
        [TestMethod]
        public void IsStencilButtonCheckedChangedReportsButtonAndKind()
        {
            LoadToolbar(true, null, out InkToolbar toolbar, out InkCanvas _);
            if (toolbar == null)
            {
                return;
            }

            RunOnUIThread.Execute(() =>
            {
                var stencil = toolbar.GetMenuButton(InkToolbarMenuKind.Stencil) as InkToolbarStencilButton;
                Verify.IsNotNull(stencil, "The default toolbar should have a stencil button.");
                if (stencil == null)
                {
                    return;
                }

                var raised = new List<(InkToolbar Sender, InkToolbarStencilButton Button, InkToolbarStencilKind Kind, bool IsChecked)>();
                global::Windows.Foundation.TypedEventHandler<InkToolbar, InkToolbarIsStencilButtonCheckedChangedEventArgs> handler =
                    (sender, args) => raised.Add((sender, args.StencilButton, args.StencilKind, sender.IsStencilButtonChecked));
                toolbar.IsStencilButtonCheckedChanged += handler;
                try
                {
                    stencil.SelectedStencil = InkToolbarStencilKind.Ruler;
                    toolbar.IsStencilButtonChecked = true;
                    toolbar.IsStencilButtonChecked = true;
                    toolbar.IsStencilButtonChecked = false;
                    stencil.SelectedStencil = InkToolbarStencilKind.Protractor;
                    toolbar.IsStencilButtonChecked = true;

                    Verify.AreEqual(3, raised.Count, "The event should be raised once per change of IsStencilButtonChecked.");
                    var expected = new[]
                    {
                        (Kind: InkToolbarStencilKind.Ruler, IsChecked: true),
                        (Kind: InkToolbarStencilKind.Ruler, IsChecked: false),
                        (Kind: InkToolbarStencilKind.Protractor, IsChecked: true),
                    };
                    for (int i = 0; i < expected.Length && i < raised.Count; i++)
                    {
                        Verify.AreEqual(toolbar, raised[i].Sender, Inv("Event {0} should come from the toolbar.", i));
                        Verify.AreEqual(stencil, raised[i].Button, Inv("Event {0} should report the toolbar's stencil button.", i));
                        Verify.AreEqual(expected[i].Kind, raised[i].Kind, Inv("Event {0} should report the stencil kind.", i));
                        Verify.AreEqual(expected[i].IsChecked, raised[i].IsChecked, Inv("Event {0} should be raised after the new value is set.", i));
                    }
                }
                finally
                {
                    toolbar.IsStencilButtonCheckedChanged -= handler;
                    toolbar.IsStencilButtonChecked = false;
                    Content = null;
                }
            });
        }

        // The size slider's peer keeps the base RangeValue pattern, announces fractional widths exactly, folds the
        // range into an explicit name, and rejects text that is not a number without changing the value. In the pen
        // flyout its name is the localized "Pen Size" plus the pen's range.
        [TestMethod]
        public void StrokeWidthSliderPeerFormatsFractionalWidthsAndRejectsNonNumbers()
        {
            RunOnUIThread.Execute(() =>
            {
                using var english = new ThreadLocaleScope("en-US", "en-GB");
                var slider = new InkToolbarStrokeWidthSlider { Minimum = 0.5, Maximum = 9, Value = 2.5 };
                AutomationProperties.SetName(slider, "Size");
                Content = slider;
                Content.UpdateLayout();

                var peer = FrameworkElementAutomationPeer.CreatePeerForElement(slider);
                var value = peer?.GetPattern(PatternInterface.Value) as IValueProvider;
                var range = peer?.GetPattern(PatternInterface.RangeValue) as IRangeValueProvider;
                Verify.IsNotNull(value, "The size slider peer should expose Value.");
                Verify.IsNotNull(range, "The size slider peer should still expose the base RangeValue pattern.");
                if (peer == null || value == null || range == null)
                {
                    return;
                }
                Verify.AreEqual(0.5, range.Minimum, "RangeValue.Minimum should be the slider minimum.");
                Verify.AreEqual(9.0, range.Maximum, "RangeValue.Maximum should be the slider maximum.");
                Verify.AreEqual(2.5, range.Value, "RangeValue.Value should be the slider value.");
                Verify.IsNull(peer.GetPattern(PatternInterface.Invoke), "The size slider should not offer Invoke.");

                Verify.AreEqual("2.5", value.Value, "A fractional width should be announced exactly.");
                Verify.AreEqual("Size, Minimum 0.5, maximum 9", peer.GetName(), "An explicit name should be followed by the range.");

                slider.Value = 2.0000001;
                Verify.AreEqual("2", value.Value, "A width that prints as a whole number should drop the trailing point.");
                slider.Value = 3;
                Verify.AreEqual("3", value.Value, "A whole width should be announced without decimals.");

                value.SetValue("4.25");
                Verify.AreEqual(4.25, slider.Value, "SetValue should accept a fractional width.");
                Verify.AreEqual("4.25", value.Value, "The fractional width should be announced exactly.");

                foreach (var text in new[] { "abc", string.Empty, "1e999" })
                {
                    int hresult = 0;
                    try
                    {
                        value.SetValue(text);
                    }
                    catch (Exception e)
                    {
                        hresult = e.HResult;
                        Log.Comment(Inv("SetValue('{0}') threw {1} (0x{2:X8}).", text, e.GetType().Name, e.HResult));
                    }
                    Verify.AreEqual(E_INVALIDARG, hresult, Inv("SetValue('{0}') should be rejected with E_INVALIDARG.", text));
                    Verify.AreEqual(4.25, slider.Value, Inv("A rejected SetValue('{0}') should not change the width.", text));
                }

                var pen = new InkToolbarBallpointPenButton();
                var configuration = new InkToolbarPenConfigurationControl();
                configuration.SetValue(InkToolbarPenConfigurationControl.PenButtonProperty, pen);
                ShowConfiguration(configuration, pen);
                var penSlider = configuration.FindVisualChildByName("PenStrokeWidthSlider");
                var penPeer = penSlider == null ? null : FrameworkElementAutomationPeer.CreatePeerForElement(penSlider);
                Verify.IsNotNull(penPeer, "The pen flyout's size slider should create a peer.");
                if (penPeer == null)
                {
                    return;
                }
                Verify.AreEqual(Inv("Pen Size, Minimum {0}, maximum {1}", pen.MinStrokeWidth, pen.MaxStrokeWidth), penPeer.GetName(),
                    "The pen flyout's size slider should be named with the pen's range.");
                Content = null;
            });
        }

        // The size slider's peer writes and reads widths with the decimal symbol of the thread's regional format.
        // SetValue still reads a '.', and a format with digits of its own, like the Persian one, keeps the '.'.
        [TestMethod]
        public void StrokeWidthSliderPeerUsesTheDecimalSymbolOfTheRegionalFormat()
        {
            RunOnUIThread.Execute(() =>
            {
                var slider = new InkToolbarStrokeWidthSlider { Minimum = 0.5, Maximum = 9, Value = 1.5 };
                AutomationProperties.SetName(slider, "Size");
                Content = slider;
                Content.UpdateLayout();

                var peer = FrameworkElementAutomationPeer.CreatePeerForElement(slider);
                var value = peer?.GetPattern(PatternInterface.Value) as IValueProvider;
                Verify.IsNotNull(value, "The size slider peer should expose Value.");
                if (value == null)
                {
                    return;
                }

                using (new ThreadLocaleScope("de-DE", "de-AT"))
                {
                    Verify.AreEqual("1,5", value.Value, "A German format should announce the width with a comma.");
                    Verify.AreEqual("Size, Minimum 0,5, maximum 9", peer.GetName(), "The range in the name should have the comma too.");

                    foreach (var text in new[] { "2,5", "2.5" })
                    {
                        slider.Value = 1.5;
                        value.SetValue(text);
                        Verify.AreEqual(2.5, slider.Value, Inv("SetValue('{0}') should set 2.5 with a German format.", text));
                    }
                }

                using (new ThreadLocaleScope("fa-IR", "ps-AF"))
                {
                    Verify.AreEqual("2.5", value.Value, "A Persian format should keep the '.' in the width.");
                    Verify.AreEqual("Size, Minimum 0.5, maximum 9", peer.GetName(), "A Persian format should keep the '.' in the range.");
                }

                Content = null;
            });
        }

        // An app can give the C runtime, which it shares with the controls, a locale that has a ','. The size slider's peer
        // still writes widths in the regional format, and still reads both its decimal symbol and a '.'.
        [TestMethod]
        public void StrokeWidthSliderPeerIgnoresTheLocaleOfTheCRuntime()
        {
            RunOnUIThread.Execute(() =>
            {
                var slider = new InkToolbarStrokeWidthSlider { Minimum = 0.5, Maximum = 9, Value = 1.5 };
                Content = slider;
                Content.UpdateLayout();

                var peer = FrameworkElementAutomationPeer.CreatePeerForElement(slider);
                var value = peer?.GetPattern(PatternInterface.Value) as IValueProvider;
                Verify.IsNotNull(value, "The size slider peer should expose Value.");
                if (value == null)
                {
                    return;
                }

                using (new CRuntimeLocaleScope("de-DE"))
                using (new ThreadLocaleScope("en-US", "en-GB"))
                {
                    Verify.AreEqual("1.5", value.Value, "An English format should announce the width with a '.'.");
                    slider.Value = 2.0000001;
                    Verify.AreEqual("2", value.Value, "A width that prints as a whole number should have no decimal symbol.");
                }

                using (new CRuntimeLocaleScope("de-DE"))
                using (new ThreadLocaleScope("de-DE", "de-AT"))
                {
                    foreach (var text in new[] { "2,5", "2.5" })
                    {
                        slider.Value = 1.5;
                        value.SetValue(text);
                        Verify.AreEqual(2.5, slider.Value, Inv("SetValue('{0}') should set 2.5 with a German format.", text));
                    }
                }

                // The test host can have numbers of its own in the C runtime, so the scope must not end with "C".
                using (new CRuntimeLocaleScope("fr-FR"))
                {
                    var found = CRuntimeLocaleScope.Current;
                    new CRuntimeLocaleScope("de-DE").Dispose();
                    Verify.AreEqual(found, CRuntimeLocaleScope.Current, "The scope should give back the locale it found.");
                }

                Content = null;
            });
        }

        // ------------------------------------------------------------------------------------------
        // Helpers
        // ------------------------------------------------------------------------------------------

        // InkToolbarCustomPen has a protected constructor, so a custom pen needs a subclass.
        private sealed class PenConfigurationCustomPen : InkToolbarCustomPen
        {
        }

        private static string Inv(string format, params object[] args)
        {
            return string.Format(CultureInfo.InvariantCulture, format, args);
        }

        private static ControlTemplate LoadTemplate(string body)
        {
            return (ControlTemplate)XamlReader.Load(
                "<ControlTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' " +
                "xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' TargetType='InkToolbarPenConfigurationControl'>" +
                body + "</ControlTemplate>");
        }

        private static List<Brush> CreateBrushes(int count)
        {
            var colors = new[]
            {
                ColorHelper.FromArgb(255, 0x10, 0x20, 0x30),
                ColorHelper.FromArgb(255, 0xE6, 0x1B, 0x1B),
                ColorHelper.FromArgb(255, 0x26, 0xE6, 0x00),
                ColorHelper.FromArgb(255, 0x00, 0x4D, 0xE6),
                ColorHelper.FromArgb(255, 0xFF, 0xAA, 0x00),
            };
            return colors.Take(count).Select(c => (Brush)new SolidColorBrush(c)).ToList();
        }

        private static WinColor? ColorOf(Brush brush)
        {
            return (brush as SolidColorBrush)?.Color;
        }

        // Colours chosen around the 7:1 WCAG threshold against a dark high-contrast background (#202020 on the
        // test VMs): #FF8C8C is 7.28:1 (kept), #FF8686 is 6.99:1 (dropped), #101010 is far below and #FFFF80 far above.
        // On a light background the very dark and very light colours swap roles, so one is still kept and one dropped.
        private static List<Brush> CreateHighContrastBrushes()
        {
            return new List<Brush>
            {
                new SolidColorBrush(ColorHelper.FromArgb(255, 0xFF, 0x8C, 0x8C)),
                new SolidColorBrush(ColorHelper.FromArgb(255, 0xFF, 0x86, 0x86)),
                new SolidColorBrush(ColorHelper.FromArgb(255, 0x10, 0x10, 0x10)),
                new SolidColorBrush(ColorHelper.FromArgb(255, 0xFF, 0xFF, 0x80)),
            };
        }

        // The system background the high-contrast filter compares against (Background, falling back to PageBackground).
        private static WinColor SystemBackground()
        {
            var settings = new UISettings();
            try
            {
                return settings.UIElementColor(UIElementType.Background);
            }
            catch (Exception)
            {
                return settings.UIElementColor(UIElementType.PageBackground);
            }
        }

        // WCAG 2.1 relative luminance of an sRGB colour (0..1).
        private static double RelativeLuminance(WinColor color)
        {
            double Channel(byte value)
            {
                double v = value / 255.0;
                return v <= 0.03928 ? v / 12.92 : Math.Pow((v + 0.055) / 1.055, 2.4);
            }
            return 0.2126 * Channel(color.R) + 0.7152 * Channel(color.G) + 0.0722 * Channel(color.B);
        }

        // WCAG contrast ratio between two colours (1..21).
        private static double ContrastRatio(WinColor a, WinColor b)
        {
            double la = RelativeLuminance(a);
            double lb = RelativeLuminance(b);
            return (Math.Max(la, lb) + 0.05) / (Math.Min(la, lb) + 0.05);
        }

        // The documented high-contrast palette rule (InkPresenter.HighContrastAdjustment, as in the OS ink engine):
        // UseOriginalColors keeps every solid colour, UseSystemColors keeps none, UseSystemColorsWhenNecessary keeps the
        // colours with at least 7:1 contrast against the system background; the kept colours stay in palette order and
        // the system ink colour is appended when it is not already among them.
        private static List<WinColor?> ExpectedHighContrastColors(List<WinColor?> palette, InkHighContrastAdjustment adjustment, WinColor systemInk, WinColor background)
        {
            var expected = new List<WinColor?>();
            bool systemPresent = false;
            foreach (var entry in palette)
            {
                if (!entry.HasValue)
                {
                    continue;
                }
                var color = entry.Value;
                bool keep = adjustment == InkHighContrastAdjustment.UseOriginalColors ||
                    (adjustment == InkHighContrastAdjustment.UseSystemColorsWhenNecessary && ContrastRatio(color, background) >= 7.0);
                if (keep)
                {
                    expected.Add(color);
                    systemPresent |= color.Equals(systemInk);
                }
            }
            if (!systemPresent)
            {
                expected.Add(systemInk);
            }
            return expected;
        }

        // Precondition: with this palette and background the default rule keeps some colours and drops others, so the
        // checked sequence differs from what UseOriginalColors and UseSystemColors would give.
        private static void VerifyDistinguishesAdjustments(List<WinColor?> palette, List<WinColor?> expected, WinColor systemInk, WinColor background)
        {
            foreach (var entry in palette)
            {
                if (!entry.HasValue)
                {
                    continue;
                }
                var color = entry.Value;
                Log.Comment(Inv("Contrast of {0} against background {1}: {2:0.000}.", FormatColor(color), FormatColor(background), ContrastRatio(color, background)));
            }
            var all = ExpectedHighContrastColors(palette, InkHighContrastAdjustment.UseOriginalColors, systemInk, background);
            var none = ExpectedHighContrastColors(palette, InkHighContrastAdjustment.UseSystemColors, systemInk, background);
            Verify.AreNotEqual(FormatColors(all), FormatColors(expected), "Precondition: at least one palette colour should fall below 7:1 against the background.");
            Verify.AreNotEqual(FormatColors(none), FormatColors(expected), "Precondition: at least one palette colour should reach 7:1 against the background.");
        }

        private static string FormatColor(WinColor color)
        {
            return Inv("#{0:X2}{1:X2}{2:X2}{3:X2}", color.A, color.R, color.G, color.B);
        }

        private static string FormatColors(List<WinColor?> colors)
        {
            return string.Join(",", colors.Select(c => c.HasValue ? FormatColor(c.Value) : "non-solid"));
        }

        // Exact, ordered comparison of the colours a palette list shows.
        private static void VerifyColors(List<WinColor?> expected, ItemsControl palette, string description)
        {
            var actual = palette.Items.Select(item => ColorOf(item as Brush)).ToList();
            Verify.AreEqual(FormatColors(expected), FormatColors(actual), description + ".");
        }

        // A width inside [min, max] that differs from 'current'.
        private static double DistinctWidth(double min, double max, double current)
        {
            double candidate = Math.Round((min + max) / 2);
            if (candidate == current)
            {
                candidate = candidate + 1 <= max ? candidate + 1 : min;
            }
            return candidate;
        }

        // The sample stroke is the only child of the template's StrokePreviewCanvas.
        private static XamlPath PreviewStroke(FrameworkElement configuration)
        {
            var canvas = configuration.FindVisualChildByName("StrokePreviewCanvas") as Canvas;
            return canvas?.Children.FirstOrDefault() as XamlPath;
        }

        private static bool IsDescendantOf(DependencyObject element, DependencyObject ancestor)
        {
            for (var current = element; current != null; current = VisualTreeHelper.GetParent(current))
            {
                if (current == ancestor)
                {
                    return true;
                }
            }
            return false;
        }

        private void ShowConfiguration(InkToolbarPenConfigurationControl configuration, InkToolbarPenButton pen)
        {
            var host = new StackPanel();
            if (pen != null)
            {
                host.Children.Add(pen);
            }
            host.Children.Add(configuration);
            Content = host;
            Content.UpdateLayout();
        }

        private static void VerifyChildNames(string[] expected, Panel panel, string message)
        {
            var actual = panel.Children.Select(child => (child as FrameworkElement)?.Name ?? "<unnamed>").ToArray();
            Verify.AreEqual(string.Join(",", expected), string.Join(",", actual), message);
        }

        private static void VerifyHighContrastItemTemplate(ListViewBase palette, string description)
        {
            var highContrastTemplate = palette.Resources.TryGetValue(HighContrastItemTemplateKey, out object value) ? value as DataTemplate : null;
            Verify.IsNotNull(highContrastTemplate, "The stock palette should define the high-contrast item template.");
            Verify.AreEqual(highContrastTemplate, palette.ItemTemplate, description + " should use the outlined (high-contrast) swatches.");
        }

        // Loads an InkToolbar (and optionally a target InkCanvas) as the test content and waits for Loaded.
        private void LoadToolbar(bool withCanvas, Action<InkToolbar> configure, out InkToolbar toolbar, out InkCanvas canvas)
        {
            InkToolbar createdToolbar = null;
            InkCanvas createdCanvas = null;
            using (var loaded = new ManualResetEvent(false))
            {
                RoutedEventHandler handler = (s, e) => loaded.Set();
                RunOnUIThread.Execute(() =>
                {
                    createdToolbar = new InkToolbar();
                    configure?.Invoke(createdToolbar);
                    var root = new StackPanel();
                    root.Children.Add(createdToolbar);
                    if (withCanvas)
                    {
                        createdCanvas = new InkCanvas { Width = 400, Height = 300 };
                        createdToolbar.TargetInkCanvas = createdCanvas;
                        root.Children.Add(createdCanvas);
                    }
                    createdToolbar.Loaded += handler;
                    Content = root;
                    Content.UpdateLayout();
                });
                bool isLoaded = loaded.WaitOne(DefaultWaitTimeInMS);
                RunOnUIThread.Execute(() => createdToolbar.Loaded -= handler);
                Verify.IsTrue(isLoaded, "The InkToolbar should raise Loaded.");
                IdleSynchronizer.Wait();
                toolbar = isLoaded ? createdToolbar : null;
                canvas = createdCanvas;
            }
        }

        private static bool ShowFlyout(IExpandCollapseProvider expandCollapse, FlyoutBase flyout, string description)
        {
            using (var opened = new ManualResetEvent(false))
            {
                EventHandler<object> handler = (s, e) => opened.Set();
                RunOnUIThread.Execute(() =>
                {
                    flyout.Opened += handler;
                    expandCollapse.Expand();
                });
                bool isOpen = opened.WaitOne(DefaultWaitTimeInMS);
                RunOnUIThread.Execute(() => flyout.Opened -= handler);
                Verify.IsTrue(isOpen, description + " should open through UIA Expand.");
                IdleSynchronizer.Wait();
                return isOpen;
            }
        }

        private static bool HideFlyout(IExpandCollapseProvider expandCollapse, FlyoutBase flyout, string description)
        {
            using (var closed = new ManualResetEvent(false))
            {
                EventHandler<object> handler = (s, e) => closed.Set();
                bool wasOpen = false;
                RunOnUIThread.Execute(() =>
                {
                    wasOpen = flyout.IsOpen;
                    flyout.Closed += handler;
                    expandCollapse.Collapse();
                });
                bool isClosed = !wasOpen || closed.WaitOne(DefaultWaitTimeInMS);
                RunOnUIThread.Execute(() => flyout.Closed -= handler);
                Verify.IsTrue(isClosed, description + " should close through UIA Collapse.");
                IdleSynchronizer.Wait();
                return isClosed;
            }
        }

        private static VisualStateGroup GetDirectionGroup(Control button)
        {
            if (button == null)
            {
                return null;
            }
            button.ApplyTemplate();
            var root = VisualTreeHelper.GetChildrenCount(button) > 0 ? VisualTreeHelper.GetChild(button, 0) as FrameworkElement : null;
            return root == null ? null : VisualStateManager.GetVisualStateGroups(root).FirstOrDefault(g => g.Name == "ButtonFlyoutDirectionStates");
        }

        private static void VerifyDirection(VisualStateGroup[] groups, string expected, string description)
        {
            for (int i = 0; i < groups.Length; i++)
            {
                Verify.AreEqual(expected, groups[i].CurrentState?.Name, Inv("{0} should put tool button {1} in {2}.", description, i, expected));
            }
        }

        private static Style GetPresenterStyle(FrameworkElement button, string description)
        {
            var flyout = FlyoutBase.GetAttachedFlyout(button) as Flyout;
            Verify.IsNotNull(flyout, description + " should have a flyout.");
            var style = flyout?.FlyoutPresenterStyle;
            Verify.IsNotNull(style, description + " should get a flyout presenter style.");
            if (style != null)
            {
                Verify.AreEqual(typeof(FlyoutPresenter), style.TargetType, description + "'s presenter style should target FlyoutPresenter.");
                VerifySetter(style, Control.PaddingProperty, new Thickness(0), description + "'s padding");
                VerifySetter(style, FrameworkElement.MinWidthProperty, 0.0, description + "'s minimum width");
                VerifySetter(style, FrameworkElement.MinHeightProperty, 0.0, description + "'s minimum height");
            }
            return style;
        }

        private static void VerifyFallbackPresenterStyle(FrameworkElement button, Brush background, Brush border, CornerRadius corner, string description)
        {
            var style = GetPresenterStyle(button, description);
            if (style == null)
            {
                return;
            }
            Verify.IsNull(style.BasedOn, description + "'s fallback style should not be based on the shadowed key.");
            VerifySetter(style, Control.BorderThicknessProperty, new Thickness(1), description + "'s fallback border thickness");
            VerifySetter(style, Control.BackgroundProperty, background, description + "'s fallback background");
            VerifySetter(style, Control.BorderBrushProperty, border, description + "'s fallback border brush");
            VerifySetter(style, Control.CornerRadiusProperty, corner, description + "'s fallback corner radius");
        }

        private static Setter FindSetter(Style style, DependencyProperty property)
        {
            return style.Setters.OfType<Setter>().FirstOrDefault(s => s.Property == property);
        }

        private static void VerifySetter(Style style, DependencyProperty property, object expected, string description)
        {
            var setter = FindSetter(style, property);
            Verify.IsNotNull(setter, description + " should be set.");
            if (setter != null)
            {
                Verify.AreEqual(expected, setter.Value, description + " should have the expected value.");
            }
        }

        private static void VerifyOptionalSetter(Style style, DependencyProperty property, object resource, string description)
        {
            var setter = FindSetter(style, property);
            if (resource == null)
            {
                Verify.IsNull(setter, description + " should be left unset when the resource is missing.");
            }
            else
            {
                Verify.IsNotNull(setter, description + " should be set from the app resource.");
                if (setter != null)
                {
                    Verify.AreEqual(resource, setter.Value, description + " should be the app resource.");
                }
            }
        }

        // Mirrors winrt TryLookup: the indexer is IMap.Lookup, which also searches merged/theme dictionaries.
        private static object TryLookup(ResourceDictionary resources, string key)
        {
            try
            {
                return resources[key];
            }
            catch (Exception)
            {
                return null;
            }
        }

        private static void RestoreResources(ResourceDictionary resources, IEnumerable<string> keys, Dictionary<string, object> saved)
        {
            foreach (var key in keys)
            {
                if (saved.TryGetValue(key, out object original))
                {
                    resources[key] = original;
                }
                else if (resources.Any(entry => Equals(entry.Key, key)))
                {
                    resources.Remove(key);
                }
            }
        }

        private static readonly Guid IIterableOfInspectableIid = new Guid("092b849b-60b1-52be-a44a-6fe8e933cbe4");
        private static readonly Guid IBindableIterableIid = new Guid("036d2c08-df29-41af-8aa2-d774be62ba6f");

        // Whether the collection's native object can be used by ItemsSource without a copy.
        private static bool IsNativelyBindable(object collection)
        {
            var nativeObject = ((WinRT.IWinRTObject)collection).NativeObject;
            foreach (var iid in new[] { IIterableOfInspectableIid, IBindableIterableIid })
            {
                if (nativeObject.TryAs(iid, out IntPtr ppv) >= 0 && ppv != IntPtr.Zero)
                {
                    Marshal.Release(ppv);
                    return true;
                }
            }
            return false;
        }

        // Gives the calling thread the regional format of a locale, and its own one back when disposed. The settings of
        // the Windows user stay as they are. What the user has changed there, such as the decimal symbol, applies only to
        // the user's own format, so the thread gets the second locale if the first one is that format.
        private sealed class ThreadLocaleScope : IDisposable
        {
            private readonly uint _previousLocale = GetThreadLocale();

            public ThreadLocaleScope(string localeName, string otherLocaleName)
            {
                if (LocaleNameToLCID(localeName, 0) == GetUserDefaultLCID())
                {
                    localeName = otherLocaleName;
                }
                Verify.IsTrue(SetThreadLocale(LocaleNameToLCID(localeName, 0)), Inv("The thread should take the locale {0}.", localeName));
            }

            public void Dispose()
            {
                SetThreadLocale(_previousLocale);
            }

            [DllImport("kernel32.dll")]
            private static extern uint GetThreadLocale();

            [DllImport("kernel32.dll")]
            private static extern bool SetThreadLocale(uint locale);

            [DllImport("kernel32.dll")]
            private static extern uint GetUserDefaultLCID();

            [DllImport("kernel32.dll", CharSet = CharSet.Unicode)]
            private static extern uint LocaleNameToLCID(string localeName, uint flags);
        }

        // Gives the C runtime of the app and the controls the numbers of a locale, and the previous ones back when disposed.
        private sealed class CRuntimeLocaleScope : IDisposable
        {
            private const int LC_NUMERIC = 4;
            private readonly string _previousLocale = Current;

            public static string Current => Marshal.PtrToStringAnsi(setlocale(LC_NUMERIC, null));

            public CRuntimeLocaleScope(string localeName)
            {
                Verify.IsTrue(setlocale(LC_NUMERIC, localeName) != IntPtr.Zero, Inv("The C runtime should take the locale {0}.", localeName));
            }

            public void Dispose()
            {
                setlocale(LC_NUMERIC, _previousLocale);
            }

            [DllImport("ucrtbase.dll", CallingConvention = CallingConvention.Cdecl, CharSet = CharSet.Ansi)]
            private static extern IntPtr setlocale(int category, string locale);
        }

        // Turns Windows high contrast on/off for the session. Call from the test thread only.
        private static class HighContrastSwitch
        {
            private const uint SPI_GETHIGHCONTRAST = 0x0042;
            private const uint SPI_SETHIGHCONTRAST = 0x0043;
            private const uint SPIF_SENDCHANGE = 0x0002;
            private const uint HCF_HIGHCONTRASTON = 0x0001;

            [StructLayout(LayoutKind.Sequential)]
            private sealed class HighContrastInfo
            {
                public uint Size;
                public uint Flags;
                public IntPtr DefaultScheme;
            }

            [DllImport("user32.dll", EntryPoint = "SystemParametersInfoW", SetLastError = true)]
            [return: MarshalAs(UnmanagedType.Bool)]
            private static extern bool SystemParametersInfo(uint action, uint param, [In, Out] HighContrastInfo info, uint winIni);

            public static bool TrySet(bool on, out int error)
            {
                var info = new HighContrastInfo { Size = (uint)Marshal.SizeOf<HighContrastInfo>() };
                if (!SystemParametersInfo(SPI_GETHIGHCONTRAST, info.Size, info, 0))
                {
                    error = Marshal.GetLastWin32Error();
                    return false;
                }
                var update = new HighContrastInfo
                {
                    Size = info.Size,
                    Flags = on ? (info.Flags | HCF_HIGHCONTRASTON) : (info.Flags & ~HCF_HIGHCONTRASTON),
                    DefaultScheme = IntPtr.Zero,
                };
                bool ok = SystemParametersInfo(SPI_SETHIGHCONTRAST, update.Size, update, SPIF_SENDCHANGE);
                error = ok ? 0 : Marshal.GetLastWin32Error();
                Log.Comment(Inv("SPI_SETHIGHCONTRAST {0}: flags 0x{1:X} -> 0x{2:X}, result={3}, error={4}.", on ? "on" : "off", info.Flags, update.Flags, ok, error));
                return ok;
            }

            // Bounded wait for AccessibilitySettings.HighContrast to reach the expected state. HighContrastChanged is
            // not available in this host, so the property is re-read on a bounded event wait.
            public static bool WaitForState(bool expected, TimeSpan timeout)
            {
                var settings = new AccessibilitySettings();
                using (var tick = new AutoResetEvent(false))
                {
                    var stopwatch = Stopwatch.StartNew();
                    while (true)
                    {
                        if (settings.HighContrast == expected)
                        {
                            Log.Comment(Inv("High contrast reached {0} after {1} ms.", expected, stopwatch.ElapsedMilliseconds));
                            return true;
                        }
                        if (stopwatch.Elapsed >= timeout)
                        {
                            return false;
                        }
                        tick.WaitOne(250);
                    }
                }
            }
        }
    }
}
