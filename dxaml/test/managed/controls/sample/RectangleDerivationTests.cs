// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Private.Infrastructure;
using WEX.TestExecution;
using WEX.TestExecution.Markup;
using Windows.Foundation;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Tests.Common;
using XamlShapes = Microsoft.UI.Xaml.Shapes;

namespace Microsoft.UI.Xaml.Tests.Controls
{
    [TestClass]
    public class RectangleDerivationTests : XamlTestsBase
    {
        private sealed class DerivedRectangle : XamlShapes.Rectangle
        {
            public bool Measured { get; private set; }
            public bool Arranged { get; private set; }

            protected override Size MeasureOverride(Size availableSize)
            {
                Measured = true;
                return base.MeasureOverride(availableSize);
            }

            protected override Size ArrangeOverride(Size finalSize)
            {
                Arranged = true;
                return base.ArrangeOverride(finalSize);
            }
        }

        [ClassInitialize]
        [TestProperty("BinaryUnderTest", "Microsoft.UI.Xaml.dll")]
        [TestProperty("RunAs", "UAP")]
        [TestProperty("UAP:Praid", "XamlManagedTAEFTests")]
        [TestProperty("Classification", "Integration")]
        public static void Setup(TestContext context) => XamlTestsBase.SetupBase(context);

        [ClassCleanup]
        public void Cleanup() => base.CommonClassCleanup();

        [TestMethod]
        public void CanDerive()
        {
            UIExecutor.Execute(() =>
            {
                var shape = new DerivedRectangle();
                var canvas = new Canvas();
                canvas.Children.Add(shape);
                TestServices.WindowHelper.WindowContent = canvas;
                try
                {
                    canvas.UpdateLayout();
                    Verify.IsTrue(shape.Measured);
                    Verify.IsTrue(shape.Arranged);
                }
                finally
                {
                    TestServices.WindowHelper.WindowContent = null;
                }
            });
        }
    }
}
