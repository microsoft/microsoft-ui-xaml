// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Diagnostics;
using Microsoft.UI;
using Microsoft.UI.Text;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Documents;
using Microsoft.UI.Xaml.Media;

namespace RenderBench;

// Lazy TextBlock layout check (RENDERBENCH_RESIZE_PAGE=textcheck, RENDERBENCH_TEXTCHECK_DIR=<dir>). A deterministic page of
// varied TextBlocks; after the first layout settles (lazy layouts released) each stage changes something that redraws
// text and saves PrintWindow + RenderTargetBitmap screenshots, so lazy on/off runs can be pixel-compared per stage.
// RENDERBENCH_TEXTCHECK_WAITDPI=<seconds>: also wait for a real display-scale change and capture after it.
static partial class TextCheck
{
    sealed record Page(Grid Root, List<TextBlock> Texts, List<Control> Hoverables, Grid Content, TextBox ImeBox);

    static Page? s_page;

    public static Grid Create()
    {
        var texts = new List<TextBlock>();
        var hoverables = new List<Control>();
        // Two columns so the whole page fits a 900x1000 window at 100% scale (nothing clipped off-screen).
        var left = new StackPanel { Spacing = 4 };
        var right = new StackPanel { Spacing = 4 };
        var content = new Grid { ColumnSpacing = 16, Padding = new Thickness(12) };
        content.ColumnDefinitions.Add(new ColumnDefinition { Width = new GridLength(400) });
        content.ColumnDefinitions.Add(new ColumnDefinition { Width = new GridLength(400) });
        Grid.SetColumn(right, 1);
        content.Children.Add(left);
        content.Children.Add(right);
        var panel = left;
        TextBlock Add(TextBlock text, double width = 400)
        {
            text.Width = width;
            text.HorizontalAlignment = HorizontalAlignment.Left;
            texts.Add(text);
            panel.Children.Add(text);
            return text;
        }

        const string lorem = "The quick brown fox jumps over the lazy dog while glyph runs are measured, arranged and drawn again.";
        Add(new TextBlock { Text = "Plain NoWrap " + lorem });
        Add(new TextBlock { Text = "Wrap " + lorem, TextWrapping = TextWrapping.Wrap });
        Add(new TextBlock { Text = "Trim char " + lorem, TextTrimming = TextTrimming.CharacterEllipsis });
        Add(new TextBlock { Text = "Trim word " + lorem, TextTrimming = TextTrimming.WordEllipsis });
        Add(new TextBlock { Text = "Center " + lorem, TextWrapping = TextWrapping.Wrap, TextAlignment = TextAlignment.Center });
        Add(new TextBlock { Text = "Right " + lorem, TextWrapping = TextWrapping.Wrap, TextAlignment = TextAlignment.Right });
        Add(new TextBlock { Text = "Justify " + lorem + " " + lorem, TextWrapping = TextWrapping.Wrap, TextAlignment = TextAlignment.Justify });
        Add(new TextBlock { Text = "Spacing 200 " + lorem, CharacterSpacing = 200, TextWrapping = TextWrapping.Wrap });
        Add(new TextBlock { Text = "LineHeight 30 " + lorem, LineHeight = 30, LineStackingStrategy = LineStackingStrategy.BlockLineHeight, TextWrapping = TextWrapping.Wrap });
        Add(new TextBlock { Text = "Consolas 13 " + lorem, FontFamily = new FontFamily("Consolas"), FontSize = 13, TextWrapping = TextWrapping.Wrap });
        Add(new TextBlock { Text = "Georgia italic 18 " + lorem, FontFamily = new FontFamily("Georgia"), FontStyle = Windows.UI.Text.FontStyle.Italic, FontSize = 18, TextWrapping = TextWrapping.Wrap });
        Add(new TextBlock { Text = "Underline + strike " + lorem, TextDecorations = Windows.UI.Text.TextDecorations.Underline | Windows.UI.Text.TextDecorations.Strikethrough, TextWrapping = TextWrapping.Wrap });
        Add(new TextBlock { Text = "Padding 8 " + lorem, Padding = new Thickness(8), TextWrapping = TextWrapping.Wrap });
        Add(new TextBlock { Text = "TextLineBounds Tight " + lorem, TextLineBounds = TextLineBounds.Tight, TextWrapping = TextWrapping.Wrap });
        panel = right;
        Add(new TextBlock { Text = "مرحبا بالعالم هذا نص عربي للاختبار 123 abc", FlowDirection = FlowDirection.RightToLeft });
        Add(new TextBlock { Text = "שלום עולם זהו טקסט בעברית לבדיקה", FlowDirection = FlowDirection.RightToLeft, TextAlignment = TextAlignment.Left });
        Add(new TextBlock { Text = "日本語のテキスト 中文文本 한국어 텍스트 mixed CJK wrap test 日本語のテキスト 中文文本", TextWrapping = TextWrapping.Wrap });
        Add(new TextBlock { Text = "Emoji 😀🎉👍🏽 🇮🇳 color font on" });
        Add(new TextBlock { Text = "Emoji 😀🎉👍🏽 color font off", IsColorFontEnabled = false });
        var runs = Add(new TextBlock { TextWrapping = TextWrapping.Wrap });
        runs.Inlines.Add(new Run { Text = "Runs: normal " });
        runs.Inlines.Add(new Run { Text = "bold ", FontWeight = FontWeights.Bold });
        runs.Inlines.Add(new Run { Text = "red ", Foreground = new SolidColorBrush(Colors.Red) });
        runs.Inlines.Add(new Italic { Inlines = { new Run { Text = "italic " } } });
        runs.Inlines.Add(new Run { Text = "big ", FontSize = 24 });
        runs.Inlines.Add(new LineBreak());
        runs.Inlines.Add(new Run { Text = "after LineBreak " + lorem });
        var link = Add(new TextBlock { TextWrapping = TextWrapping.Wrap });
        link.Inlines.Add(new Run { Text = "Inline hyperlink: " });
        link.Inlines.Add(new Hyperlink { Inlines = { new Run { Text = "click me" } } });
        link.Inlines.Add(new Run { Text = " and more text after it." });
        Add(new TextBlock { Text = "Opacity 0.5 " + lorem, Opacity = 0.5, TextWrapping = TextWrapping.Wrap });
        Add(new TextBlock { Text = "Small 10 " + lorem, FontSize = 10, TextWrapping = TextWrapping.Wrap });
        Add(new TextBlock { Text = "Large 28 Semibold", FontSize = 28, FontWeight = FontWeights.SemiBold });

        var row = new StackPanel { Orientation = Orientation.Horizontal, Spacing = 8 };
        foreach (var control in new Control[]
        {
            new Button { Content = "Button text" },
            new HyperlinkButton { Content = "HyperlinkButton" },
            new Microsoft.UI.Xaml.Controls.Primitives.ToggleButton { Content = "ToggleButton" },
            new CheckBox { Content = "CheckBox" },
        })
        {
            hoverables.Add(control);
            row.Children.Add(control);
        }
        right.Children.Insert(0, row);
        var imeBox = new TextBox { Header = "IME TextBox", PlaceholderText = "Type here with the Japanese IME", Width = 400, HorizontalAlignment = HorizontalAlignment.Left };
        right.Children.Add(imeBox);

        var root = new Grid { Background = new SolidColorBrush(Colors.White), RequestedTheme = ElementTheme.Light };
        root.Children.Add(content);
        s_page = new Page(root, texts, hoverables, content, imeBox);
        return root;
    }

    public static async Task RunAsync(ISceneHost host, Func<int, Task> frames)
    {
        var page = s_page!;
        string dir = Environment.GetEnvironmentVariable("RENDERBENCH_TEXTCHECK_DIR") ?? Path.Combine(Path.GetTempPath(), "textcheck");
        Directory.CreateDirectory(dir);
        var counters_log = new List<string>();
        var log = new List<string> { $"lazy={Environment.GetEnvironmentVariable("WINUI_ELEMENT_LAZY_TEXTLAYOUT") ?? "0"}" };

        async Task Capture(string stage)
        {
            await frames(3);
            await Task.Delay(700);
            await frames(2);
            Win32.SaveClientScreenshot(host.Hwnd, Path.Combine(dir, $"{stage}.window.bmp"), ScreenshotMethod.PrintWindow);
            var target = new Microsoft.UI.Xaml.Media.Imaging.RenderTargetBitmap();
            await target.RenderAsync(page.Root);
            var buffer = await target.GetPixelsAsync();
            byte[] pixels = System.Runtime.InteropServices.WindowsRuntime.WindowsRuntimeBufferExtensions.ToArray(buffer);
            Win32.WriteBmp(Path.Combine(dir, $"{stage}.xaml.bmp"), target.PixelWidth, target.PixelHeight, pixels);
            string sizes = string.Join(";", page.Texts.Select(t => FormattableString.Invariant($"{t.ActualWidth:F2}x{t.ActualHeight:F2}")));
            log.Add($"{stage} scale={page.Root.XamlRoot.RasterizationScale} sizes={sizes}");
            if (Environment.GetEnvironmentVariable("WINUI_ELEMENT_MEMSTATS") is { Length: > 0 } stats && File.Exists(stats))
            {
                using var reader = new StreamReader(new FileStream(stats, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete));
                var counters = reader.ReadToEnd().Split('\n').Select(l => l.Trim())
                    .Where(l => l.StartsWith("LazyTextLayout.alive") || l.StartsWith("LazyTextLayout.created"));
                counters_log.Add($"{stage} {string.Join(" ", counters)}");
            }
        }

        await Task.Delay(1500);
        await Capture("01-baseline");

        // Foreground change on every other TextBlock: a pure redraw, no re-measure.
        for (int i = 0; i < page.Texts.Count; i += 2)
        {
            page.Texts[i].Foreground = new SolidColorBrush(Colors.DarkRed);
        }
        await Capture("02-foreground");

        // Hover: PointerOver visual state on the controls (their ContentPresenter TextBlocks get a new inherited foreground).
        foreach (var control in page.Hoverables)
        {
            VisualStateManager.GoToState(control, "PointerOver", false);
        }
        await Capture("03-hover");
        foreach (var control in page.Hoverables)
        {
            VisualStateManager.GoToState(control, "Normal", false);
        }
        await Capture("04-unhover");

        // Opacity and decoration changes.
        for (int i = 1; i < page.Texts.Count; i += 3)
        {
            page.Texts[i].TextDecorations = Windows.UI.Text.TextDecorations.Underline;
        }
        page.Texts[0].Opacity = 0.6;
        await Capture("05-decorations");

        // Re-measure: FontWeight on every third TextBlock.
        for (int i = 0; i < page.Texts.Count; i += 3)
        {
            page.Texts[i].FontWeight = FontWeights.Bold;
        }
        await Capture("06-fontweight");

        // Theme flip and back (brush resources re-resolve).
        page.Root.RequestedTheme = ElementTheme.Dark;
        await Capture("07-dark");
        page.Root.RequestedTheme = ElementTheme.Light;
        await Capture("08-light");

        // Selection turned on after the layout was released, then a programmatic selection (hit-testing path).
        for (int i = 0; i < 6; i++)
        {
            page.Texts[i].IsTextSelectionEnabled = true;
            page.Texts[i].Select(page.Texts[i].ContentStart.GetPositionAtOffset(2, LogicalDirection.Forward),
                page.Texts[i].ContentStart.GetPositionAtOffset(12, LogicalDirection.Forward));
        }
        page.Texts[1].Focus(FocusState.Programmatic);
        await Capture("09-selection");

        // Hit-testing on released layouts (no re-measure): character rects at a few offsets of every other TextBlock.
        var rects = new List<string>();
        for (int i = 6; i < page.Texts.Count; i++)
        {
            var text = page.Texts[i];
            foreach (int offset in new[] { 0, 5, 30 })
            {
                var position = text.ContentStart.GetPositionAtOffset(offset, LogicalDirection.Forward);
                if (position is not null)
                {
                    var r = position.GetCharacterRect(LogicalDirection.Forward);
                    rects.Add(FormattableString.Invariant($"{r.X:F2},{r.Y:F2},{r.Width:F2},{r.Height:F2}"));
                }
            }
            rects.Add(FormattableString.Invariant($"base={text.BaselineOffset:F2}"));
        }
        log.Add("hittest " + string.Join(";", rects));
        await Capture("10-hittest");

        // Realization scale change (DPI proxy): a 1.5x RenderTransform makes text re-rasterize at a new scale.
        page.Content.RenderTransform = new ScaleTransform { ScaleX = 1.5, ScaleY = 1.5 };
        await Capture("11-scale150");
        page.Content.RenderTransform = null;
        await Capture("12-scale100");

        if (Environment.GetEnvironmentVariable("RENDERBENCH_TEXTCHECK_INPUT") == "1")
        {
            await RealInputStagesAsync(host, page, Capture, log, frames);
        }
        if (Environment.GetEnvironmentVariable("RENDERBENCH_TEXTCHECK_UIA") == "1")
        {
            // The runner reads every element through UIA (what Narrator uses) while the layouts are released.
            await RearmAsync(page, frames);
            await Capture("24-pre-uia");
            log.Add($"uia handshake ok={await HandshakeAsync(dir, "uia", 240)}");
            await Capture("25-after-uia");
        }
        if (Environment.GetEnvironmentVariable("RENDERBENCH_TEXTCHECK_REALDPI") == "1")
        {
            await RearmAsync(page, frames);
            await RealDpiStagesAsync(dir, page, Capture, log);
        }
        if (int.TryParse(Environment.GetEnvironmentVariable("RENDERBENCH_TEXTCHECK_WAITDPI"), out int waitSeconds) && waitSeconds > 0)
        {
            double before = page.Root.XamlRoot.RasterizationScale;
            log.Add($"waiting {waitSeconds}s for a display-scale change from {before}");
            File.WriteAllLines(Path.Combine(dir, "log.txt"), log);
            var clock = Stopwatch.StartNew();
            while (page.Root.XamlRoot.RasterizationScale == before && clock.Elapsed.TotalSeconds < waitSeconds)
            {
                await Task.Delay(250);
            }
            await Task.Delay(1500);
            await Capture("28-realdpi-manual");
        }
        File.WriteAllLines(Path.Combine(dir, "log.txt"), log);
        File.WriteAllLines(Path.Combine(dir, "counters.txt"), counters_log);
    }
}
