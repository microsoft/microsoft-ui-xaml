// Copyright (c) Microsoft Corporation.
// Licensed under the MIT License.

using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Media;
using Windows.Foundation;
using Inking = Windows.UI.Input.Inking;

namespace InkLab
{
    // InkToolbarCustomPen sample: a flat rectangular nib, rotated 45 degrees, that ignores pressure.
    public sealed class CalligraphyPen : InkToolbarCustomPen
    {
        public int CreateCount { get; private set; }

        protected override Inking.InkDrawingAttributes CreateInkDrawingAttributesCore(Brush brush, double strokeWidth)
        {
            CreateCount++;
            var attributes = new Inking.InkDrawingAttributes
            {
                PenTip = Inking.PenTipShape.Rectangle,
                Size = new Size(strokeWidth, strokeWidth * 2),
                IgnorePressure = true,
                FitToCurve = false,
                PenTipTransform = System.Numerics.Matrix3x2.CreateRotation((float)(System.Math.PI / 4)),
            };
            if (brush is SolidColorBrush solid)
            {
                attributes.Color = solid.Color;
            }
            return attributes;
        }
    }
}
