// Copyright (c) Microsoft Corporation.
// Licensed under the MIT License.
using System;
using System.Collections.Generic;
using Microsoft.UI.Xaml.Controls;
using Windows.Foundation;

namespace BindTestbed
{
    public struct StructSettings
    {
        public static double Width { get; set; }
        public static Size Size { get; set; }
    }

    public struct NestedGeometry
    {
        public Size Size { get; set; }
        public Size SizeField;
        public int Unchanged;
    }

    internal sealed partial class TwoWayStructTests : UserControl
    {
        private Size _size = new Size(10, 20);
        private Rect _rect = new Rect(1, 2, 3, 4);
        private NestedGeometry _geometry = new NestedGeometry
        {
            Size = new Size(30, 40),
            SizeField = new Size(31, 41),
            Unchanged = 71
        };
        private int _sizeWrites;
        private int _rectWrites;
        private int _geometryWrites;

        public Size MySize
        {
            get => _size;
            set { _size = value; ++_sizeWrites; }
        }

        public Rect MyRect
        {
            get => _rect;
            set { _rect = value; ++_rectWrites; }
        }

        public NestedGeometry Geometry
        {
            get => _geometry;
            set { _geometry = value; ++_geometryWrites; }
        }

        public List<Size> Sizes { get; } = new List<Size> { new Size(50, 60), new Size(70, 80) };
        public Dictionary<string, Size> SizeMap { get; } = new Dictionary<string, Size>
        {
            ["first"] = new Size(90, 100),
            ["other"] = new Size(110, 120)
        };

        public Size SizeField = new Size(130, 140);
        public Size[] SizeArray { get; } = new[] { new Size(150, 160), new Size(170, 180) };

        public TwoWayStructTests()
        {
            StructSettings.Width = 190;
            StructSettings.Size = new Size(200, 210);
            InitializeComponent();
        }

        public void RunTests()
        {
            // Exercise the generated listeners directly without showing a window.
            Bindings.Update();
            Verify(SizeWidth.Value == 10 && RectX.Value == 1 && NestedWidth.Value == 30 &&
                NestedFieldWidth.Value == 31 && ListWidth.Value == 50 && MapHeight.Value == 100 &&
                FieldWidth.Value == 130 && ArrayWidth.Value == 150 &&
                StaticWidth.Value == 190 && StaticSizeWidth.Value == 200,
                "Initial source values must reach all targets");
            Verify(_sizeWrites == 0 && _rectWrites == 0 && _geometryWrites == 0,
                "Initializing targets must not write back");

            SizeWidth.Value = 42.25;
            Verify(_size.Width == 42.25 && _size.Height == 20 && _sizeWrites == 1,
                "Size.Width must persist once and preserve Height");
            SizeWidth.Value = 0;
            Verify(_size.Width == 0 && _size.Height == 20 && _sizeWrites == 2,
                "Repeated updates must read the latest struct and allow zero width");
            RectX.Value = -12.5;
            Verify(_rect.X == -12.5 && _rect.Y == 2 && _rect.Width == 3 && _rect.Height == 4 &&
                _rectWrites == 1, "Rect.X must persist once and preserve the other fields");
            NestedWidth.Value = 7.5;
            NestedFieldWidth.Value = 8.5;
            Verify(_geometry.Size.Width == 7.5 && _geometry.Size.Height == 40 &&
                _geometry.SizeField.Width == 8.5 && _geometry.SizeField.Height == 41 &&
                _geometry.Unchanged == 71 && _geometryWrites == 2,
                "Nested properties and fields must write back through the outer struct");
            ListWidth.Value = 25.5;
            Verify(Sizes[0].Width == 25.5 && Sizes[0].Height == 60 &&
                Sizes[1].Width == 70 && Sizes[1].Height == 80,
                "List element updates must preserve siblings");
            MapHeight.Value = 3.5;
            Verify(SizeMap["first"].Width == 90 && SizeMap["first"].Height == 3.5 &&
                SizeMap["other"].Width == 110 && SizeMap["other"].Height == 120,
                "Dictionary element updates must preserve siblings");
            FieldWidth.Value = 2.5;
            ArrayWidth.Value = 3.5;
            Verify(SizeField.Width == 2.5 && SizeField.Height == 140 &&
                SizeArray[0].Width == 3.5 && SizeArray[0].Height == 160 &&
                SizeArray[1].Width == 170 && SizeArray[1].Height == 180,
                "Direct mutable fields and array elements must remain writable");
            StaticWidth.Value = 191.5;
            StaticSizeWidth.Value = 222.5;
            Verify(StructSettings.Width == 191.5 && StructSettings.Size.Width == 222.5 &&
                StructSettings.Size.Height == 210,
                "Static members declared on structs must not treat the declaring type as a value");
        }

        private static void Verify(bool condition, string message)
        {
            if (!condition)
            {
                throw new InvalidOperationException(message);
            }
        }
    }
}
