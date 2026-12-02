// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Microsoft.UI.Xaml.Controls.Tabular;
using Microsoft.UI.Xaml.Data;
using MUXControlsTestApp.Utilities;
using System;
using System.Collections.Generic;
using System.Collections.ObjectModel;
using System.Linq;

using WEX.TestExecution;
using WEX.TestExecution.Markup;

using static Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.TableViewTestHelpers;
using static Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.TableViewShapingTestHelpers;
using static Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.TableViewBindingTestHelpers;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    // How TableView identifies, lays out and addresses the groups of a view: group identity, subgroups and the group
    // verbs on them.
    [TestClass]
    public class TableViewGroupShapesTests : TableViewApiTestBase
    {
        [TestMethod]
        [TestProperty("Description", "Verifies two groups whose double keys differ only past the sixth decimal place are separate groups: collapsing one leaves the other expanded.")]
        public void VerifyCloseDoubleGroupKeysAreSeparateGroups()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                var items = new ObservableCollection<RatedPerson>
                {
                    new RatedPerson("Asha", 0.1000001),
                    new RatedPerson("Diego", 0.1000002),
                };
                tableView = CreateBindingTable(MakeShapingView(items, groupPath: "Rating").View);
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() => tableView.CollapseGroup(0.1000002));

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                var projected = GetProjectedItems(tableView);
                Verify.AreEqual(2, projected.Count(item => !(item is RatedPerson)), "One header per key.");
                VerifySequence(new[] { "Asha" }, projected.OfType<RatedPerson>().Select(person => person.Name).ToList(),
                    "only the collapsed group's row is hidden");
            });
        }
    }

    internal sealed class RatedPerson
    {
        public RatedPerson(string name, double rating)
        {
            Name = name;
            Rating = rating;
        }

        public string Name { get; }
        public string Role => "Rated";
        public double Rating { get; }
    }
}
