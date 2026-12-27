// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using MUXControlsTestApp.Utilities;

using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Markup;
using System.Collections.Generic;
using Common;

using WEX.TestExecution;
using WEX.TestExecution.Markup;
using WEX.Logging.Interop;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    [TestClass]
    public partial class RadioButtonsCoverageTests : ApiTestBase
    {
        // Scenario: a RadioButtons whose ControlTemplate has no ItemsRepeater part (<Grid/> only) is put in the tree, given an
        //     ItemsSource, a SelectedIndex, a MaxColumns, disabled and then given a new ItemsSource.
        // Expected: none of this throws; there are never any item containers (ContainerFromIndex is null for valid and
        //     invalid indices); the SelectedIndex that was set is retained (selection is deferred until a repeater could
        //     realize the items, so replacing the ItemsSource does not clear it) and no item is reported as selected.
        // Failure means: RadioButtons::OnApplyTemplate / ContainerFromIndex depend on the template providing the repeater and
        //     crash or return stale containers for custom templates that omit it, or the deferred selection is lost.
        [TestMethod]
        public void VerifyRadioButtonsWithTemplateWithoutRepeaterHasNoContainers()
        {
            RadioButtons radioButtons = null;

            RunOnUIThread.Execute(() =>
            {
                radioButtons = new RadioButtons()
                {
                    Template = (ControlTemplate)XamlReader.Load(
                        "<ControlTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' TargetType='RadioButtons'><Grid/></ControlTemplate>"),
                    ItemsSource = new List<string>() { "A", "B", "C" }
                };
                Content = radioButtons;
                Content.UpdateLayout();
            });
            IdleSynchronizer.Wait();

            RunOnUIThread.Execute(() =>
            {
                Verify.IsNull(radioButtons.ContainerFromIndex(0), "There is no repeater, so there are no containers.");
                Verify.IsNull(radioButtons.ContainerFromIndex(2));
                Verify.IsNull(radioButtons.ContainerFromIndex(-1));
                Verify.IsNull(radioButtons.ContainerFromIndex(100));

                radioButtons.SelectedIndex = 1;
                Verify.AreEqual(1, radioButtons.SelectedIndex, "The selected index that was set reads back.");
                Verify.IsNull(radioButtons.ContainerFromIndex(1));

                radioButtons.MaxColumns = 2;
                Verify.AreEqual(2, radioButtons.MaxColumns);

                radioButtons.IsEnabled = false;
                Verify.IsFalse(radioButtons.IsEnabled);
                radioButtons.IsEnabled = true;

                radioButtons.ItemsSource = new List<string>() { "X" };
                Verify.AreEqual(1, radioButtons.SelectedIndex, "The deferred selection is retained when the ItemsSource is replaced.");
                Verify.IsNull(radioButtons.SelectedItem, "No item is reported as selected without a repeater.");
                Verify.IsNull(radioButtons.ContainerFromIndex(0));
            });
            IdleSynchronizer.Wait();
        }
    }
}
