// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Common;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Markup;
using Microsoft.UI.Xaml.Media;
using MUXControlsTestApp.Utilities;
using WEX.TestExecution.Markup;
using WEX.TestExecution;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    [TestClass]
    public partial class NavigationViewCoveragePart1Tests : ApiTestBase
    {
        [TestMethod]
        public void GeneratedTooltipTracksLiveContent()
        {
            RunOnUIThread.Execute(() =>
            {
                var nav = CreateNavigationView(NavigationViewPaneDisplayMode.LeftCompact);
                nav.IsPaneOpen = false;
                var item = Item("First label");
                var custom = Item("First label");
                var appTooltip = new ToolTip { Content = "Application tooltip" };
                ToolTipService.SetToolTip(custom, appTooltip);
                nav.MenuItems.Add(item);
                nav.MenuItems.Add(custom);
                Show(nav);
                Verify.AreEqual("First label", ToolTipService.GetToolTip(item));

                var states = new (object Content, string Expected)[]
                {
                    // Verify a fresh generated tooltip before each case that must clear it.
                    ("Replacement label", "Replacement label"),
                    (new TextBlock { Text = "Not a string" }, null),
                    ("Label before empty", "Label before empty"),
                    ("", null),
                    ("Label before null", "Label before null"),
                    (null, null),
                    ("Current label", "Current label")
                };
                foreach (var state in states)
                {
                    item.Content = state.Content;
                    custom.Content = state.Content is TextBlock ? new TextBlock { Text = "Custom item visual" } : state.Content;
                    Verify.AreEqual(state.Expected, ToolTipService.GetToolTip(item), "Content changes update the generated tooltip.");
                    Verify.AreSame(appTooltip, ToolTipService.GetToolTip(custom), "An application tooltip wins over generated content.");
                    Verify.AreEqual("Application tooltip", appTooltip.Content);
                }

                nav.IsPaneOpen = true;
                nav.UpdateLayout();
                Verify.IsNull(ToolTipService.GetToolTip(item));
                Verify.AreSame(appTooltip, ToolTipService.GetToolTip(custom));
                nav.IsPaneOpen = false;
                nav.UpdateLayout();
                Verify.AreEqual("Current label", ToolTipService.GetToolTip(item), "Reclosing must not restore an older label.");
            });
        }

        [TestMethod]
        public void CustomTooltipPartFollowsPaneAndContent()
        {
            RunOnUIThread.Execute(() =>
            {
                var nav = CreateNavigationView(NavigationViewPaneDisplayMode.LeftCompact);
                nav.IsPaneOpen = false;
                var item = Item("Initial");
                item.Template = (ControlTemplate)XamlReader.Load(@"
                    <ControlTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'
                                     xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' TargetType='NavigationViewItem'>
                        <Grid x:Name='TooltipSurface' Background='Transparent' MinHeight='36'>
                            <ToolTipService.ToolTip>
                                <ToolTip x:Name='ToolTip'/>
                            </ToolTipService.ToolTip>
                            <ContentPresenter Content='{TemplateBinding Content}'/>
                        </Grid>
                    </ControlTemplate>");
                nav.MenuItems.Add(item);
                Show(nav);
                var surface = item.FindVisualChildByName("TooltipSurface") as Grid;
                Verify.IsNotNull(surface, "The custom template must realize its tooltip surface Grid.");
                if (surface == null)
                {
                    return;
                }
                var tooltip = ToolTipService.GetToolTip(surface) as ToolTip;
                Verify.IsNotNull(tooltip, "Use the actual tooltip attached to the custom template surface.");
                if (tooltip == null)
                {
                    return;
                }
                Verify.IsTrue(tooltip.IsEnabled);
                Verify.AreEqual("Initial", tooltip.Content);
                Verify.IsNull(ToolTipService.GetToolTip(item), "The enabled template tooltip must not have a duplicate on the item.");

                nav.IsPaneOpen = true;
                nav.UpdateLayout();
                Verify.IsFalse(tooltip.IsEnabled);
                Verify.IsNull(tooltip.Content);
                item.Content = "Renamed while open";
                Verify.IsFalse(tooltip.IsEnabled);
                Verify.IsNull(tooltip.Content);

                nav.IsPaneOpen = false;
                nav.UpdateLayout();
                Verify.IsTrue(tooltip.IsEnabled);
                Verify.AreEqual("Renamed while open", tooltip.Content);
                Verify.IsNull(ToolTipService.GetToolTip(item), "Reclosing must not generate a second tooltip on the item.");
                item.Content = "";
                Verify.IsFalse(tooltip.IsEnabled);
                Verify.IsNull(tooltip.Content);
                Verify.IsNull(ToolTipService.GetToolTip(item), "The legacy part is not an implicit tooltip on the item.");
                item.Content = "Restored";
                Verify.IsTrue(tooltip.IsEnabled);
                Verify.AreEqual("Restored", tooltip.Content);
                Verify.IsNull(ToolTipService.GetToolTip(item), "Restoring the label must only restore the template tooltip.");
            });
        }
    }
}
