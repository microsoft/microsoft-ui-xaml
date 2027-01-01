// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Automation;
using Microsoft.UI.Xaml.Automation.Peers;
using Microsoft.UI.Xaml.Automation.Provider;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Controls.Tabular;
using Microsoft.UI.Xaml.Data;
using Microsoft.UI.Xaml.Input;
using Microsoft.UI.Xaml.Markup;
using Microsoft.UI.Xaml.Media;
using MUXControlsTestApp.Utilities;
using System;
using System.Collections.Generic;
using System.Collections.ObjectModel;
using System.Linq;

using WEX.Logging.Interop;
using WEX.TestExecution;
using WEX.TestExecution.Markup;

using static Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.TableViewTestHelpers;
using static Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.TableViewShapingTestHelpers;
using static Microsoft.UI.Xaml.Tests.MUXControls.ApiTests.TableViewGroupingTestHelpers;

namespace Microsoft.UI.Xaml.Tests.MUXControls.ApiTests
{
    // Category 9 of the TableView test plan: grouping and group headers.
    //
    // SUBJECT. What the CONTROL does with a grouped source: the TableViewGroupInfo projection the
    // headers bind to, header content templating, the expand/collapse verbs, GroupExpanding/GroupCollapsed, and
    // the header's visual states.
    //
    // NOT THE SUBJECT. The grouping algebra belongs to CollectionViewSource (one header per key,
    // group order, add-creates-group, key changes), and §12 owns the group header's
    // automation peer (ExpandCollapse, GridItem spanning, name, control type). Plan section 9.0
    // writes the split up.
    //
    // FIXTURE. Six people over three roles, deliberately uneven: Designer x2, Engineer x3 and a
    // single-member Architect group, so group-boundary handling is exercised at both ends. Group
    // order follows first appearance: Designer, Engineer, Architect.
    [TestClass]
    public class TableViewGroupingTests : TableViewApiTestBase
    {
        #region 9.1 TableViewGroupInfo

        [TestMethod]
        [TestProperty("Description", "Verifies TableViewGroupInfo reports the group's key and member count.")]
        public void VerifyGroupInfoReportsKeyAndItemCount()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateGroupedTable();
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                var expected = new[]
                {
                    new { Key = "Designer", Count = 2 },
                    new { Key = "Engineer", Count = 3 },
                    new { Key = "Architect", Count = 1 },
                };

                for (var i = 0; i < expected.Length; i++)
                {
                    var info = GetGroupInfo(tableView, i);
                    if (info == null)
                    {
                        return;
                    }

                    Verify.AreEqual(expected[i].Key, info.Key as string, $"Group {i} must carry its own key.");
                    Verify.AreEqual(expected[i].Count, info.ItemCount, $"Group {i} ('{expected[i].Key}') must report its member count.");
                }
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies groups produced by GroupBy start expandable and expanded.")]
        public void VerifyGroupInfoExpandabilityDefaults()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateGroupedTable();
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                for (var i = 0; i < 3; i++)
                {
                    var info = GetGroupInfo(tableView, i);
                    if (info == null)
                    {
                        return;
                    }

                    Verify.IsTrue(info.IsExpandable, $"Group {i} has members, so it must be expandable (TableView.idl:338).");
                    Verify.IsTrue(info.IsExpanded, $"Group {i} must start expanded so its data is reachable.");
                }
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies KeyText and ItemCountText produce the display strings the built-in header template binds.")]
        public void VerifyGroupInfoKeyTextAndItemCountText()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateGroupedTable();
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                var info = GetGroupInfo(tableView, 1);
                if (info == null)
                {
                    return;
                }

                Verify.AreEqual("Engineer", info.KeyText, "KeyText is the key's display string (TableView.idl:343).");

                // The surrounding wording is a localized resource, so only the count is pinned.
                Log.Comment($"ItemCountText for the Engineer group: '{info.ItemCountText}'.");
                Verify.IsFalse(string.IsNullOrEmpty(info.ItemCountText), "ItemCountText must not be empty.");
                Verify.IsTrue(info.ItemCountText.Contains("3"),
                    $"ItemCountText must carry the member count, was '{info.ItemCountText}'.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies collapsing a group raises PropertyChanged for IsExpanded on its TableViewGroupInfo.")]
        public void VerifyGroupInfoRaisesPropertyChangedOnExpandCollapse()
        {
            TableView tableView = null;
            TableViewGroupInfo info = null;
            var raised = new List<string>();

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateGroupedTable();
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                info = GetGroupInfo(tableView, 0);
                if (info == null)
                {
                    return;
                }

                info.PropertyChanged += (sender, args) => raised.Add(args.PropertyName);

                tableView.CollapseGroup(info.Key);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                if (info == null)
                {
                    return;
                }

                Verify.IsFalse(info.IsExpanded, "The group must read back collapsed.");
                Verify.IsTrue(raised.Contains("IsExpanded"),
                    $"PropertyChanged must be raised for IsExpanded; saw [{string.Join(", ", raised)}].");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies an add to a group updates the same TableViewGroupInfo instance and notifies.")]
        public void VerifyGroupInfoItemCountUpdatesInPlaceWithNotification()
        {
            TableView tableView = null;
            CollectionViewSource source = null;
            ObservableCollection<ShapedPerson> items = null;
            TableViewGroupInfo captured = null;
            var raised = new List<string>();

            RunOnUIThread.Execute(() =>
            {
                items = new ObservableCollection<ShapedPerson>(MakeShapedPeople());
                source = MakeShapingView(items, "Role");

                tableView = CreateGroupedTable(source.View);
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                captured = GetGroupInfo(tableView, 0);
                if (captured == null)
                {
                    return;
                }

                Verify.AreEqual(2, captured.ItemCount, "Precondition: the Designer group starts with two members.");
                captured.PropertyChanged += (sender, args) => raised.Add(args.PropertyName);

                items.Add(new ShapedPerson("Nadia", "Designer", "Studio"));
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                if (captured == null)
                {
                    return;
                }

                // The info objects are pooled and rewritten rather than rebuilt - that is the point
                // of the in-place contract - so the captured reference is only good for proving a
                // notification fired. Group state itself is read back through the header.
                Verify.IsTrue(raised.Contains("ItemCount"),
                    $"PropertyChanged must be raised for ItemCount; saw [{string.Join(", ", raised)}].");

                var current = GetGroupInfo(tableView, 0);
                if (current == null)
                {
                    return;
                }

                Verify.AreEqual("Designer", current.Key as string, "The first group is still the Designer group.");
                Verify.AreEqual(3, current.ItemCount,
                    "The group the header is bound to must report the new count (TableView.idl:329-330).");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies with two GroupDescriptions TableViewGroupInfo.Level is 0 for top-level group headers and 1 for nested ones, also through ICustomPropertyProvider.")]
        public void VerifyGroupInfoReportsNestingLevel()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                var cvs = MakeShapingView(MakeShapedPeople(), "DepartmentName");
                cvs.GroupDescriptions.Add(new PropertyGroupDescription("Role"));
                tableView = CreateShapedTable(cvs.View);
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                // Header ordinals: Studio 0, Designer 1, Platform 2, Engineer 3.
                var expected = new[] { ("Studio", 0), ("Designer", 1), ("Platform", 0), ("Engineer", 1) };
                for (var i = 0; i < expected.Length; i++)
                {
                    var (key, level) = expected[i];
                    var info = GetGroupInfo(tableView, i);
                    if (info == null)
                    {
                        return;
                    }

                    Verify.AreEqual(key, info.Key as string, $"Precondition: header {i} is the {key} group.");
                    Verify.AreEqual(level, info.Level, $"Header {i} ('{key}') must report its 0-based nesting depth.");
                    Verify.AreEqual(level, ((ICustomPropertyProvider)(object)info).GetCustomProperty("Level")?.GetValue(info), $"Header {i} ('{key}'): {{Binding Level}} reads the same depth.");
                }
            });
        }

        #endregion

        #region 9.2 Group header rendering

        [TestMethod]
        [TestProperty("Description", "Verifies the default group header renders the group key and member count.")]
        public void VerifyDefaultGroupHeaderShowsKeyAndCount()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateGroupedTable();
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                var text = HeaderText(tableView, 1);
                Log.Comment($"Default group header text: '{text}'.");

                Verify.IsTrue(text.Contains("Engineer"), $"The default header must show the key, was '{text}'.");
                Verify.IsTrue(text.Contains("3"), $"The default header must show the member count, was '{text}'.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies TableViewGroupInfo describes its own properties to {Binding} through ICustomPropertyProvider, for an expanded group, a collapsed group and a non-string key.")]
        public void VerifyGroupInfoProvidesCustomProperties()
        {
            // A trimmed app's metadata can't describe TableViewGroupInfo, so {Binding} relies on this.
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateGroupedTable();
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                VerifyCustomProperties(GetGroupInfo(tableView, 0), "expanded group");
                GetExpandCollapseProvider(tableView, 1).Collapse();
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                var info = GetGroupInfo(tableView, 1);
                Verify.IsTrue(info?.IsExpandable == true && info?.IsExpanded == false, "Precondition: the group must be expandable but collapsed, so the two getters differ.");
                VerifyCustomProperties(info, "collapsed group");

                tableView = CreateGroupedTable(MakeShapingView(MakeShapedPeople(), "NameLength").View);
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                var info = GetGroupInfo(tableView, 1);
                // An int key differs from its string KeyText by type; it must also differ from ItemCount.
                Verify.IsTrue(info?.Key is int && !Equals(info.Key, (object)info.ItemCount), "Precondition: the group must have an int key that differs from its item count.");
                VerifyCustomProperties(info, "int key");
            });
        }

        private static void VerifyCustomProperties(TableViewGroupInfo info, string context)
        {
            var provider = (object)info as ICustomPropertyProvider;
            Verify.IsNotNull(provider, $"TableViewGroupInfo must implement ICustomPropertyProvider ({context}).");
            if (provider == null)
            {
                return;
            }

            Verify.AreEqual(info.KeyText, provider.GetStringRepresentation(), $"The string representation is the key text ({context}).");
            // C#/WinRT routes ToString() only to an IStringable declared in metadata, so ask for it explicitly.
            Verify.AreEqual(info.KeyText, ((global::Windows.Foundation.IStringable)(object)info).ToString(), $"IStringable reports the key text too ({context}).");
            Verify.AreEqual("Microsoft.UI.Xaml.Controls.Tabular.TableViewGroupInfo", provider.Type?.FullName, $"The provider's type is the runtime class ({context}).");
            Verify.IsNull(provider.GetCustomProperty("NoSuchProperty"), $"An unknown name has no property ({context}).");
            Verify.IsNull(provider.GetIndexedProperty("KeyText", typeof(string)), $"There are no indexed properties ({context}).");

            var expected = new (string Name, Type Type, object Value)[]
            {
                ("Key", typeof(object), info.Key),
                ("KeyText", typeof(string), info.KeyText),
                ("ItemCount", typeof(int), info.ItemCount),
                ("ItemCountText", typeof(string), info.ItemCountText),
                ("IsExpandable", typeof(bool), info.IsExpandable),
                ("IsExpanded", typeof(bool), info.IsExpanded),
            };
            foreach (var (name, type, value) in expected)
            {
                var property = provider.GetCustomProperty(name);
                Verify.IsNotNull(property, $"{name} must be resolvable by name ({context}).");
                if (property == null)
                {
                    continue;
                }

                Verify.AreEqual(name, property.Name, $"{name}: Name ({context}).");
                Verify.IsTrue(property.CanRead, $"{name}: CanRead ({context}).");
                Verify.IsFalse(property.CanWrite, $"{name}: read-only ({context}).");
                Verify.AreEqual(type, property.Type, $"{name}: Type ({context}).");
                Verify.AreEqual(value, property.GetValue(info), $"{name}: GetValue must read the projected value ({context}).");
            }
        }

        [TestMethod]
        [TestProperty("Description", "Verifies the default group header shows each group's key and count text and follows an in-place count change.")]
        public void VerifyDefaultGroupHeaderShowsGroupKeyAndCountText()
        {
            TableView tableView = null;
            ObservableCollection<ShapedPerson> items = null;

            RunOnUIThread.Execute(() =>
            {
                items = new ObservableCollection<ShapedPerson>(MakeShapedPeople());
                var source = MakeShapingView(items, "Role");
                tableView = CreateGroupedTable(source.View);
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                var keys = new[] { "Designer", "Engineer", "Architect" };
                for (var i = 0; i < keys.Length; i++)
                {
                    VerifyDefaultGroupHeaderText(GetGroupHeader(tableView, i), keys[i], $"group {i}");
                }

                items.Add(new ShapedPerson("Nadia", "Designer", "Studio"));
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(3, GetGroupInfo(tableView, 0).ItemCount, "Precondition: the Designer group grew in place.");
                VerifyDefaultGroupHeaderText(GetGroupHeader(tableView, 0), "Designer", "after an in-place count change");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a copy of the default group header template keeps its own binding converter.")]
        public void VerifyCopiedDefaultGroupHeaderTemplateKeepsItsConverter()
        {
            const string converterKey = "TableViewTestGroupKeyBracketConverter";
            TableView tableView = null;
            ObservableCollection<ShapedPerson> items = null;

            RunOnUIThread.Execute(() =>
            {
                Application.Current.Resources[converterKey] = new GroupKeyBracketConverter();

                // Same root and element names as the built-in template, as a copy-and-edit restyle would have.
                var template = (DataTemplate)XamlReader.Load(
                    $@"<DataTemplate xmlns=""http://schemas.microsoft.com/winfx/2006/xaml/presentation""
                                     xmlns:x=""http://schemas.microsoft.com/winfx/2006/xaml"">
                           <StackPanel x:Name=""TableViewDefaultGroupHeaderContentRoot"" Orientation=""Horizontal"">
                               <TextBlock x:Name=""{DefaultGroupHeaderKeyTextName}""
                                          Text=""{{Binding KeyText, Mode=OneWay, Converter={{StaticResource {converterKey}}}}}"" />
                               <TextBlock x:Name=""{DefaultGroupHeaderCountTextName}"" Text=""{{Binding ItemCountText, Mode=OneWay}}"" />
                           </StackPanel>
                       </DataTemplate>");

                items = new ObservableCollection<ShapedPerson>(MakeShapedPeople());
                var source = MakeShapingView(items, "Role");
                tableView = CreateGroupedTable(source.View);
                tableView.GroupHeaderTemplate = template;
                LoadContent(tableView);
            });

            try
            {
                SettleLayout(tableView);

                RunOnUIThread.Execute(() =>
                {
                    VerifyDefaultGroupHeaderText(GetGroupHeader(tableView, 0), "[Designer]", "copied template");
                    items.Add(new ShapedPerson("Nadia", "Designer", "Studio"));
                });

                SettleLayout(tableView);

                RunOnUIThread.Execute(() =>
                    VerifyDefaultGroupHeaderText(GetGroupHeader(tableView, 0), "[Designer]", "copied template after an in-place count change"));
            }
            finally
            {
                RunOnUIThread.Execute(() => Application.Current.Resources.Remove(converterKey));
            }
        }

        [TestMethod]
        [TestProperty("Description", "Verifies GroupHeaderTemplate replaces the default group header content.")]
        public void VerifyGroupHeaderTemplateApplies()
        {
            TableView tableView = null;
            DataTemplate template = null;

            RunOnUIThread.Execute(() =>
            {
                template = CreateMarkerTemplate("A:");

                tableView = CreateGroupedTable();
                tableView.GroupHeaderTemplate = template;

                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                var header = GetGroupHeader(tableView, 0);

                Verify.AreEqual(template, header.ContentTemplate,
                    "GroupHeaderTemplate must reach the header's ContentTemplate (TableView.idl:380-383).");

                var text = HeaderText(tableView, 0);

                // The marker proves the app template rendered; the key proves Content really is the
                // TableViewGroupInfo the template binds against.
                Verify.AreEqual("A:Designer", text, $"The app template must render, was '{text}'.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies replacing GroupHeaderTemplate on a loaded table rebuilds realized headers.")]
        public void VerifyGroupHeaderTemplateChangeAfterLoadUpdatesLive()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateGroupedTable();
                tableView.GroupHeaderTemplate = CreateMarkerTemplate("A:");

                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("A:Designer", HeaderText(tableView, 0), "Precondition: the first template rendered.");
                tableView.GroupHeaderTemplate = CreateMarkerTemplate("B:");
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("B:Designer", HeaderText(tableView, 0),
                    "A realized header must rebuild against the new template.");
                Verify.AreEqual("B:Engineer", HeaderText(tableView, 1),
                    "Every realized header must rebuild, not only the first.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies clearing GroupHeaderTemplate reverts headers to the default content.")]
        public void VerifyClearingGroupHeaderTemplateRevertsToTheStyleDefault()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateGroupedTable();
                tableView.GroupHeaderTemplate = CreateMarkerTemplate("A:");

                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("A:Designer", HeaderText(tableView, 0), "Precondition: the app template applied.");
                tableView.GroupHeaderTemplate = null;
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                var text = HeaderText(tableView, 0);
                Log.Comment($"Group header text after clearing the template: '{text}'.");

                Verify.IsFalse(text.StartsWith("A:"), "The app template must be gone.");
                Verify.IsTrue(text.Contains("Designer"),
                    $"Clearing the override must revert to the Style's default content (TableView.idl:381-383), was '{text}'.");

                VerifyDefaultGroupHeaderText(GetGroupHeader(tableView, 0), "Designer", "after clearing the template");
                VerifyDefaultGroupHeaderText(GetGroupHeader(tableView, 1), "Engineer", "after clearing the template");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a group header spans the whole column set rather than a single column.")]
        public void VerifyGroupHeaderSpansAllColumns()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateGroupedTable();
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                var header = GetGroupHeader(tableView, 0);
                if (header == null)
                {
                    return;
                }

                var columnsWidth = tableView.Columns.Sum(column => column.ActualWidth);
                var firstColumnWidth = tableView.Columns[0].ActualWidth;

                Log.Comment($"Group header width {header.ActualWidth}, columns total {columnsWidth}, first column {firstColumnWidth}.");

                Verify.IsGreaterThan(header.ActualWidth, firstColumnWidth,
                    "A group header must be wider than a single column - it is a section break, not a cell.");

                // The band sizes itself from the visible-column sum - the same total the cells panel
                // uses - so a header and a row of cells line up edge to edge. The row's own border
                // stretches past that to the viewport, so the row is not the yardstick.
                Verify.IsLessThan(Math.Abs(header.ActualWidth - columnsWidth), 1.0,
                    $"A group header must span the whole column set; header {header.ActualWidth}, columns {columnsWidth}.");
            });
        }

        #endregion

        #region 9.3 Expand and collapse

        [TestMethod]
        [TestProperty("Description", "Verifies ExpandAllGroups and CollapseAllGroups are safe no-ops on an ungrouped source.")]
        public void VerifyExpandAndCollapseAllOnUngroupedSourceAreNoOps()
        {
            TableView tableView = null;
            List<string> before = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateGroupedTable(MakeShapedPeople());
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() => before = GetProjectedLabels(tableView, includeCount: false));

            RunOnUIThread.Execute(() =>
            {
                tableView.CollapseAllGroups();
                tableView.ExpandAllGroups();
                tableView.CollapseAllGroups();
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
                VerifySequence(before, GetProjectedLabels(tableView, includeCount: false),
                    "expand/collapse must not touch an ungrouped source (TableView.idl:557-559)"));
        }

        [TestMethod]
        [TestProperty("Description", "Verifies CollapseAllGroups leaves only group headers projected.")]
        public void VerifyCollapseAllGroupsHidesDataRowsKeepsHeaders()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateGroupedTable();
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() => tableView.CollapseAllGroups());

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                VerifySequence(
                    new[] { "#Designer", "#Engineer", "#Architect" },
                    GetProjectedLabels(tableView, includeCount: false),
                    "a full collapse must leave one header per group and no data rows");

                for (var i = 0; i < 3; i++)
                {
                    var info = GetGroupInfo(tableView, i);
                    if (info == null)
                    {
                        return;
                    }

                    Verify.IsFalse(info.IsExpanded, $"Group {i} must report itself collapsed.");
                }
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies ExpandAllGroups restores the full projection after a collapse.")]
        public void VerifyExpandAllGroupsRestoresDataRows()
        {
            TableView tableView = null;
            List<string> before = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateGroupedTable();
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() => before = GetProjectedLabels(tableView, includeCount: false));

            RunOnUIThread.Execute(() => tableView.CollapseAllGroups());

            SettleLayout(tableView);

            RunOnUIThread.Execute(() => tableView.ExpandAllGroups());

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
                VerifySequence(before, GetProjectedLabels(tableView, includeCount: false),
                    "a collapse/expand round trip must restore the same projection"));
        }

        [TestMethod]
        [TestProperty("Description", "Verifies collapsing one group leaves the other groups untouched.")]
        public void VerifyToggleSingleGroupUpdatesOnlyThatGroup()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateGroupedTable();
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() => GetExpandCollapseProvider(tableView, 0).Collapse());

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                VerifySequence(
                    new[] { "#Designer", "#Engineer", "Diego", "Rafa", "Owen", "#Architect", "Mei" },
                    GetProjectedLabels(tableView, includeCount: false),
                    "only the collapsed group may lose its rows");

                var collapsed = GetGroupInfo(tableView, 0);
                var untouched = GetGroupInfo(tableView, 1);
                if (collapsed == null || untouched == null)
                {
                    return;
                }

                Verify.IsFalse(collapsed.IsExpanded, "The toggled group is collapsed.");
                Verify.IsTrue(untouched.IsExpanded, "Per-group state must be per group, not global.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a collapsed group stays collapsed across an unrelated source update.")]
        public void VerifyCollapsedGroupStatePersistsAcrossSourceUpdate()
        {
            TableView tableView = null;
            ObservableCollection<ShapedPerson> items = null;

            RunOnUIThread.Execute(() =>
            {
                items = new ObservableCollection<ShapedPerson>(MakeShapedPeople());
                var source = MakeShapingView(items, "Role");

                tableView = CreateGroupedTable(source.View);
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() => GetExpandCollapseProvider(tableView, 0).Collapse());

            SettleLayout(tableView);

            // An add to a DIFFERENT group: nothing about this touches the collapsed one.
            RunOnUIThread.Execute(() => items.Add(new ShapedPerson("Nadia", "Engineer", "Platform")));

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                var info = GetGroupInfo(tableView, 0);
                if (info == null)
                {
                    return;
                }

                Verify.IsFalse(info.IsExpanded, "A data update must not re-expand what the user collapsed.");

                var labels = GetProjectedLabels(tableView, includeCount: false);
                Verify.IsFalse(labels.Contains("Asha"),
                    $"The collapsed group must still contribute no data rows; saw [{string.Join(", ", labels)}].");
                Verify.IsTrue(labels.Contains("Nadia"), "The added row must appear in its own group.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a collapse does not pull focus back to its header once focus has left the table.")]
        public void VerifyGroupFocusRestoreSkippedWhenFocusLeftTable()
        {
            TableView tableView = null;
            Button button = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateGroupedTable();
                button = new Button { Content = "Outside" };
                var panel = new StackPanel();
                panel.Children.Add(tableView);
                panel.Children.Add(button);
                LoadContent(panel);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                // The collapse captures the focused header for a restore after the deferred reshape.
                Verify.IsTrue(GetGroupHeader(tableView, 0).Focus(FocusState.Keyboard), "Precondition: the header takes keyboard focus.");
                GetExpandCollapseProvider(tableView, 0).Collapse();
                Verify.IsTrue(button.Focus(FocusState.Programmatic), "Precondition: the button takes focus.");
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(ReferenceEquals(button, FocusManager.GetFocusedElement(tableView.XamlRoot)),
                    "Focus that has left the table must not be pulled back to the collapsed header.");
                Verify.IsFalse(GetGroupInfo(tableView, 0)?.IsExpanded ?? true, "The group must still collapse.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies collapsing the group of the selected row clears selection, and neither re-expanding nor a later reshape restores it.")]
        public void VerifyGroupCollapseDropsSelectionOfHiddenRow()
        {
            TableView tableView = null;
            CollectionViewSource source = null;
            var changes = 0;

            RunOnUIThread.Execute(() =>
            {
                source = MakeShapingView(MakeShapedPeople(), "Role");

                tableView = CreateGroupedTable(source.View);
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                tableView.SelectionChanged += (s, e) => changes++;
                tableView.Select(GetProjectedLabels(tableView, includeCount: false).IndexOf("Asha"));
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("Asha", Person(tableView.SelectedItem)?.Name, "Asha is selected.");
                Verify.AreEqual(1, changes, "One SelectionChanged for the select.");
                GetExpandCollapseProvider(tableView, 0).Collapse();
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsNull(tableView.SelectedItem, "Collapsing Designer hides Asha and clears selection.");
                Verify.AreEqual(2, changes, "One SelectionChanged for the clear.");
                tableView.ExpandAllGroups();
            });

            SettleLayout(tableView);

            // A Reset-driven reshape must not resurrect the selection the collapse cleared.
            RunOnUIThread.Execute(() => source.SortDescriptions.Add(new SortDescription("Name", CollectionViewSortDirection.Ascending)));

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsNull(tableView.SelectedItem, "Re-expanding and reshaping must not restore the selection.");
                Verify.AreEqual(2, changes, "No further SelectionChanged.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies toggling a focused group header at the bottom of a long grouped table keeps it in view instead of jumping the viewport to an earlier group.")]
        public void VerifyFocusedBottomGroupToggleKeepsViewport()
        {
            const int groupCount = 40;
            const int perGroup = 3;
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                var people = new List<ShapedPerson>();
                for (var g = 0; g < groupCount; g++)
                {
                    for (var p = 0; p < perGroup; p++)
                    {
                        people.Add(new ShapedPerson($"P{g:D2}-{p}", $"G{g:D2}", "Dept"));
                    }
                }

                tableView = CreateTableView(MakeShapingView(people, "Role").View, headers: new[] { "Name", "Role" }, width: 600, height: 300);
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            // Virtualized extents are estimates, so re-target the end until it stops moving.
            for (var attempt = 0; attempt < 5; attempt++)
            {
                var atEnd = false;
                RunOnUIThread.Execute(() =>
                {
                    var scroller = GetBodyScroller(tableView);
                    atEnd = scroller.ScrollableHeight > 0 && Math.Abs(scroller.VerticalOffset - scroller.ScrollableHeight) < 0.5;
                    if (!atEnd)
                    {
                        scroller.ChangeView(null, scroller.ScrollableHeight, null, true);
                    }
                });
                SettleLayout(tableView);
                if (atEnd)
                {
                    break;
                }
            }

            foreach (var targetGroup in new[] { groupCount - 1, groupCount - 2 })
            {
                var key = $"G{targetGroup:D2}";
                double groupHeight = 0.0;

                RunOnUIThread.Execute(() =>
                {
                    var header = FindRealizedGroupHeader(tableView, key);
                    Verify.IsNotNull(header, $"Precondition: the header of {key} is realized at the bottom.");
                    groupHeight = header.ActualHeight + (perGroup * GetRealizedRows(tableView).Select(r => r.ActualHeight).DefaultIfEmpty(0.0).Max());
                    Verify.IsTrue(header.Focus(FocusState.Keyboard), $"Precondition: the {key} header takes keyboard focus.");
                    VerifyGroupHeaderInViewport(tableView, key, "before any toggle");
                });

                for (var cycle = 0; cycle < 2; cycle++)
                {
                    foreach (var expand in new[] { false, true })
                    {
                        double offsetBefore = 0.0;
                        var context = $"{key} cycle {cycle} after {(expand ? "expand" : "collapse")}";

                        RunOnUIThread.Execute(() =>
                        {
                            offsetBefore = GetBodyScroller(tableView).VerticalOffset;
                            var header = FindRealizedGroupHeader(tableView, key);
                            Verify.IsNotNull(header, $"The {key} header is realized ({context}).");
                            var provider = FrameworkElementAutomationPeer.CreatePeerForElement(header)
                                .GetPattern(PatternInterface.ExpandCollapse) as IExpandCollapseProvider;
                            if (expand)
                            {
                                provider.Expand();
                            }
                            else
                            {
                                provider.Collapse();
                            }
                        });

                        // The focus restore runs on LayoutUpdated after the deferred reshape.
                        SettleLayout(tableView);
                        SettleLayout(tableView);

                        RunOnUIThread.Execute(() =>
                        {
                            var scroller = GetBodyScroller(tableView);
                            var offsetAfter = scroller.VerticalOffset;
                            Log.Comment($"{context}: offset {offsetBefore:F1} -> {offsetAfter:F1}, scrollable {scroller.ScrollableHeight:F1}.");

                            var focused = FocusManager.GetFocusedElement(tableView.XamlRoot) as TableViewGroupHeader;
                            Verify.AreEqual(key, (focused?.Content as TableViewGroupInfo)?.Key as string,
                                $"Keyboard focus stays on the toggled header ({context}).");
                            Verify.AreEqual(expand, GetGroupInfoByKey(tableView, key)?.IsExpanded ?? !expand,
                                $"The group reports the requested state ({context}).");
                            VerifyGroupHeaderInViewport(tableView, key, context);

                            // Beyond clamping at the end of the extent, scroll anchoring may shift by at most one group.
                            var maxBackward = Math.Max(0.0, offsetBefore - scroller.ScrollableHeight) + groupHeight + 0.5;
                            Verify.IsLessThanOrEqual(offsetBefore - offsetAfter, maxBackward,
                                $"The viewport must not jump to an earlier group ({context}).");
                        });
                    }
                }
            }
        }

        [TestMethod]
        [TestProperty("Description", "Verifies toggling a focused group header whose realized neighbours are collapsed group headers keeps the viewport, even when ItemsRepeater rescues focus onto a header outside it.")]
        [TestProperty("data:Edge", "{Top, Bottom}")]
        public void VerifyFocusedGroupToggleAmongCollapsedHeadersKeepsViewport()
        {
            var edge = ((string)TestContext.DataRow["Edge"]).Trim();
            const int groupCount = 40;
            const int perGroup = 3;
            const string key = "G20";
            TableView tableView = null;
            var focusLog = new List<string>();
            var rescuedHeaders = new List<string>();
            var toggling = false;

            RunOnUIThread.Execute(() =>
            {
                var people = new List<ShapedPerson>();
                for (var g = 0; g < groupCount; g++)
                {
                    for (var p = 0; p < perGroup; p++)
                    {
                        people.Add(new ShapedPerson($"P{g:D2}-{p}", $"G{g:D2}", "Dept"));
                    }
                }

                tableView = CreateTableView(MakeShapingView(people, "Role").View, headers: new[] { "Name", "Role" }, width: 600, height: 300);
                tableView.GotFocus += (s, e) =>
                {
                    if (!toggling)
                    {
                        return;
                    }

                    var scroller = GetBodyScroller(tableView);
                    var element = e.OriginalSource as FrameworkElement;
                    var header = element as TableViewGroupHeader;
                    var top = double.NaN;
                    try
                    {
                        top = element?.TransformToVisual(scroller).TransformPoint(new global::Windows.Foundation.Point(0.0, 0.0)).Y ?? double.NaN;
                    }
                    catch (ArgumentException)
                    {
                        // The element left the tree between focus and this handler.
                    }

                    var inView = top >= -0.5 && top + element.ActualHeight <= scroller.ViewportHeight + 0.5;
                    var name = header != null ? $"header {(header.Content as TableViewGroupInfo)?.Key}" : element?.GetType().Name ?? "<null>";
                    focusLog.Add($"{name} top {top:F1} {(inView ? "in view" : "outside the viewport")}");
                    if (header != null && !Equals((header.Content as TableViewGroupInfo)?.Key, key) && !inView)
                    {
                        rescuedHeaders.Add(name);
                    }
                };
                LoadContent(tableView);
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() => tableView.CollapseAllGroups());
            SettleLayout(tableView);

            // Bring the target header in, expand it, then align it with the requested viewport edge so its
            // neighbour on that side is a collapsed header realized outside the viewport.
            for (var attempt = 0; attempt < 6; attempt++)
            {
                var done = false;
                RunOnUIThread.Execute(() =>
                {
                    var scroller = GetBodyScroller(tableView);
                    var header = FindRealizedGroupHeader(tableView, key);
                    if (header == null)
                    {
                        var repeater = GetRowsRepeater(tableView);
                        var anyHeight = (VisualTreeHelper.GetChild(repeater, 0) as FrameworkElement)?.ActualHeight ?? 0.0;
                        scroller.ChangeView(null, 20 * Math.Max(anyHeight, 30.0), null, true);
                        return;
                    }

                    var info = header.Content as TableViewGroupInfo;
                    if (!info.IsExpanded)
                    {
                        (FrameworkElementAutomationPeer.CreatePeerForElement(header).GetPattern(PatternInterface.ExpandCollapse) as IExpandCollapseProvider).Expand();
                        return;
                    }

                    var top = header.TransformToVisual(scroller).TransformPoint(new global::Windows.Foundation.Point(0.0, 0.0)).Y;
                    var delta = edge == "Top" ? top : top + header.ActualHeight - scroller.ViewportHeight;
                    done = Math.Abs(delta) < 0.5;
                    if (!done)
                    {
                        scroller.ChangeView(null, scroller.VerticalOffset + delta, null, true);
                    }
                });
                SettleLayout(tableView);
                if (done)
                {
                    break;
                }
            }

            RunOnUIThread.Execute(() =>
            {
                var header = FindRealizedGroupHeader(tableView, key);
                Verify.IsNotNull(header, $"Precondition: the {key} header is realized.");
                Verify.IsTrue((header.Content as TableViewGroupInfo).IsExpanded, $"Precondition: {key} is expanded.");
                Verify.IsTrue(header.Focus(FocusState.Keyboard), $"Precondition: the {key} header takes keyboard focus.");
                var scroller = GetBodyScroller(tableView);
                var headerTop = header.TransformToVisual(scroller).TransformPoint(new global::Windows.Foundation.Point(0.0, 0.0)).Y;
                var edgeDelta = edge == "Top" ? headerTop : headerTop + header.ActualHeight - scroller.ViewportHeight;
                Verify.IsLessThan(Math.Abs(edgeDelta), 1.0,
                    $"Precondition: the {key} header is aligned with the {edge} viewport edge (header top {headerTop:F1}, height {header.ActualHeight:F1}, viewport {scroller.ViewportHeight:F1}).");
                VerifyGroupHeaderInViewport(tableView, key, $"{edge} edge before any toggle");
            });
            SettleLayout(tableView);

            for (var cycle = 0; cycle < 2; cycle++)
            {
                foreach (var expand in new[] { false, true })
                {
                    double offsetBefore = 0.0;
                    double topBefore = 0.0;
                    var context = $"{edge} edge cycle {cycle} after {(expand ? "expand" : "collapse")}";

                    RunOnUIThread.Execute(() =>
                    {
                        var scroller = GetBodyScroller(tableView);
                        offsetBefore = scroller.VerticalOffset;
                        var header = FindRealizedGroupHeader(tableView, key);
                        Verify.IsNotNull(header, $"The {key} header is realized ({context}).");
                        topBefore = header.TransformToVisual(scroller).TransformPoint(new global::Windows.Foundation.Point(0.0, 0.0)).Y;
                        focusLog.Clear();
                        toggling = true;
                        var provider = FrameworkElementAutomationPeer.CreatePeerForElement(header)
                            .GetPattern(PatternInterface.ExpandCollapse) as IExpandCollapseProvider;
                        if (expand)
                        {
                            provider.Expand();
                        }
                        else
                        {
                            provider.Collapse();
                        }
                    });

                    SettleLayout(tableView);
                    SettleLayout(tableView);

                    RunOnUIThread.Execute(() =>
                    {
                        toggling = false;
                        var scroller = GetBodyScroller(tableView);
                        var header = FindRealizedGroupHeader(tableView, key);
                        var topAfter = header?.TransformToVisual(scroller).TransformPoint(new global::Windows.Foundation.Point(0.0, 0.0)).Y ?? double.NaN;
                        Log.Comment($"{context}: offset {offsetBefore:F1} -> {scroller.VerticalOffset:F1}, header top {topBefore:F1} -> {topAfter:F1}, scrollable {scroller.ScrollableHeight:F1}; focus: {(focusLog.Count == 0 ? "<unchanged>" : string.Join(" | ", focusLog))}.");

                        var focused = FocusManager.GetFocusedElement(tableView.XamlRoot) as TableViewGroupHeader;
                        Verify.AreEqual(key, (focused?.Content as TableViewGroupInfo)?.Key as string,
                            $"Keyboard focus stays on the toggled header ({context}).");
                        VerifyGroupHeaderInViewport(tableView, key, context);

                        // Estimated extents can settle by a few pixels; revealing a rescued header jumps far more.
                        Verify.IsLessThan(Math.Abs(topAfter - topBefore), header?.ActualHeight ?? 0.0,
                            $"The toggled header must keep its place in the viewport ({context}).");
                    });
                }
            }

            if (rescuedHeaders.Count == 0)
            {
                Log.Warning($"ItemsRepeater's focus rescue never landed on a group header outside the viewport ({edge} edge), so the rescued-focus path was not exercised; the viewport and focus checks above still passed.");
            }
            else
            {
                Log.Comment($"Focus rescues on group headers outside the viewport: {string.Join(", ", rescuedHeaders)}.");
            }
        }

        private static TableViewGroupHeader FindRealizedGroupHeader(TableView tableView, string key)
        {
            var repeater = GetRowsRepeater(tableView);
            return Enumerable.Range(0, VisualTreeHelper.GetChildrenCount(repeater))
                .Select(i => VisualTreeHelper.GetChild(repeater, i) as TableViewGroupHeader)
                .FirstOrDefault(h => h != null && repeater.GetElementIndex(h) >= 0 &&
                    Equals((h.Content as TableViewGroupInfo)?.Key, key));
        }

        private static TableViewGroupInfo GetGroupInfoByKey(TableView tableView, string key)
            => FindRealizedGroupHeader(tableView, key)?.Content as TableViewGroupInfo;

        private static void VerifyGroupHeaderInViewport(TableView tableView, string key, string context)
        {
            var header = FindRealizedGroupHeader(tableView, key);
            Verify.IsNotNull(header, $"The {key} header must stay realized ({context}).");
            if (header == null)
            {
                return;
            }

            var scroller = GetBodyScroller(tableView);
            var top = header.TransformToVisual(scroller).TransformPoint(new global::Windows.Foundation.Point(0.0, 0.0)).Y;
            Verify.IsTrue(top >= -0.5 && top + header.ActualHeight <= scroller.ViewportHeight + 0.5,
                $"The {key} header must stay fully in the viewport ({context}): top {top:F1}, height {header.ActualHeight:F1}, viewport {scroller.ViewportHeight:F1}.");
        }

        #endregion

        #region 9.4 Group edge cases

        [TestMethod]
        [TestProperty("Description", "Verifies a group with exactly one member renders a header and one row.")]
        public void VerifySingleItemGroupRenders()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateGroupedTable();
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                var info = GetGroupInfo(tableView, 2);
                if (info == null)
                {
                    return;
                }

                Verify.AreEqual("Architect", info.Key as string, "The third group is the single-member one.");
                Verify.AreEqual(1, info.ItemCount, "A single-member group reports one member.");

                var labels = GetProjectedLabels(tableView, includeCount: false);
                var headerIndex = labels.IndexOf("#Architect");

                Verify.IsTrue(headerIndex >= 0, "The single-member group must still get a header.");
                Verify.AreEqual(labels.Count - 1, headerIndex + 1, "Its one row must follow the header.");
                Verify.AreEqual("Mei", labels[headerIndex + 1], "The row under the header is the group's only member.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies external SetValue on the read-only IsExpanded and IsExpandable DPs is reverted and changes nothing.")]
        public void VerifyReadOnlyDependencyPropertiesRejectExternalWrites()
        {
            TableView tableView = null;
            List<string> before = null;
            var events = 0;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateGroupedTable();
                tableView.GroupExpanding += (s, e) => events++;
                tableView.GroupCollapsed += (s, e) => events++;
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                before = GetProjectedLabels(tableView, includeCount: false);
                var header = GetGroupHeader(tableView, 0);
                header.SetValue(TableViewGroupHeader.IsExpandedProperty, false);
                header.SetValue(TableViewGroupHeader.IsExpandableProperty, false);

                Verify.IsTrue(header.IsExpanded, "An external IsExpanded write must be reverted.");
                Verify.IsTrue(header.IsExpandable, "An external IsExpandable write must be reverted.");
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                VerifySequence(before, GetProjectedLabels(tableView, includeCount: false), "rejected writes must not reshape");
                Verify.AreEqual(0, events, "Rejected writes must raise no group events.");
                Verify.AreEqual(ExpandCollapseState.Expanded, GetExpandCollapseProvider(tableView, 0).ExpandCollapseState,
                    "The peer must still report the real state.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies removing a group's last member removes its header.")]
        public void VerifyGroupRemovedWhenLastItemRemoved()
        {
            TableView tableView = null;
            ObservableCollection<ShapedPerson> items = null;

            RunOnUIThread.Execute(() =>
            {
                items = new ObservableCollection<ShapedPerson>(MakeShapedPeople());
                var source = MakeShapingView(items, "Role");

                tableView = CreateGroupedTable(source.View);
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            // Mei is the only Architect.
            RunOnUIThread.Execute(() => items.Remove(items.First(person => person.Role == "Architect")));

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
                VerifySequence(
                    new[] { "#Designer", "Asha", "Ines", "#Engineer", "Diego", "Rafa", "Owen" },
                    GetProjectedLabels(tableView, includeCount: false),
                    "an emptied group must not leave its header behind"));
        }

        #endregion

        #region 9.5 Group header visual states

        [TestMethod]
        [TestProperty("Description", "Verifies the group header's ExpansionStates follow IsExpanded.")]
        public void VerifyGroupHeaderExpansionVisualStates()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateGroupedTable();
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
                Verify.AreEqual("Expanded", GetCurrentVisualState(GetGroupHeader(tableView, 0), "ExpansionStates"),
                    "An expanded group must be in the Expanded state (TableView.idl:372)."));

            RunOnUIThread.Execute(() => tableView.CollapseGroup(GetGroupInfo(tableView, 0).Key));

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
                Verify.AreEqual("Collapsed", GetCurrentVisualState(GetGroupHeader(tableView, 0), "ExpansionStates"),
                    "A collapsed group must be in the Collapsed state."));
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a group with members stays in the Expandable state whether expanded or collapsed.")]
        public void VerifyGroupHeaderExpandabilityVisualStates()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateGroupedTable();
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
                Verify.AreEqual("Expandable", GetCurrentVisualState(GetGroupHeader(tableView, 0), "ExpandabilityStates"),
                    "A group with members must be in the Expandable state (TableView.idl:373)."));

            RunOnUIThread.Execute(() => tableView.CollapseGroup(GetGroupInfo(tableView, 0).Key));

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
                Verify.AreEqual("Expandable", GetCurrentVisualState(GetGroupHeader(tableView, 0), "ExpandabilityStates"),
                    "Collapsing a group with members must not change its expandability state."));
        }

        #endregion

        #region ExpandGroup, CollapseGroup and the group events

        [TestMethod]
        [TestProperty("Description", "Verifies CollapseGroup/ExpandGroup change only the named group and raise GroupCollapsed/GroupExpanding once each, with no event for a no-op or an unknown key.")]
        public void VerifyExpandAndCollapseGroupRaiseGroupEvents()
        {
            TableView tableView = null;
            var events = new List<string>();

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateGroupedTable();
                tableView.GroupExpanding += (s, e) => events.Add("E:" + e.GroupKey);
                tableView.GroupCollapsed += (s, e) => events.Add("C:" + e.GroupKey);
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                tableView.CollapseGroup("Engineer");
                tableView.CollapseGroup("Engineer");
                tableView.CollapseGroup("NoSuchGroup");
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                VerifySequence(new[] { "#Designer", "Asha", "Ines", "#Engineer", "#Architect", "Mei" },
                    GetProjectedLabels(tableView, includeCount: false), "only Engineer collapses");
                Verify.AreEqual("C:Engineer", string.Join(",", events), "One GroupCollapsed for the one change; none for the no-op or unknown key.");
                events.Clear();
                tableView.ExpandGroup("Engineer");
                tableView.ExpandGroup("Designer");
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                VerifySequence(new[] { "#Designer", "Asha", "Ines", "#Engineer", "Diego", "Rafa", "Owen", "#Architect", "Mei" },
                    GetProjectedLabels(tableView, includeCount: false), "Engineer expands again");
                Verify.AreEqual("E:Engineer", string.Join(",", events), "One GroupExpanding for Engineer; none for the already-expanded Designer.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies GroupExpanding is raised before the group expands.")]
        public void VerifyGroupExpandingIsRaisedBeforeTheStateChanges()
        {
            TableView tableView = null;
            bool? expandedInHandler = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateGroupedTable();
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() => tableView.CollapseGroup("Designer"));

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                var info = GetGroupInfoByKey(tableView, "Designer");
                tableView.GroupExpanding += (s, e) => expandedInHandler = info.IsExpanded;
                tableView.ExpandGroup("Designer");
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(false, expandedInHandler, "GroupExpanding must be raised while the group is still collapsed.");
                Verify.IsTrue(GetGroupInfoByKey(tableView, "Designer").IsExpanded, "The group must then expand.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies CollapseAllGroups and ExpandAllGroups raise one event per group whose state changes, and none for groups already in that state.")]
        public void VerifyBulkExpandCollapseRaisesOneEventPerChangedGroup()
        {
            TableView tableView = null;
            var events = new List<string>();

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateGroupedTable();
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() => tableView.CollapseGroup("Designer"));

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                tableView.GroupExpanding += (s, e) => events.Add("E:" + e.GroupKey);
                tableView.GroupCollapsed += (s, e) => events.Add("C:" + e.GroupKey);
                tableView.CollapseAllGroups();
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("C:Architect,C:Engineer", string.Join(",", events.OrderBy(e => e, StringComparer.Ordinal)),
                    "CollapseAllGroups must raise GroupCollapsed once for each group it changed.");
                events.Clear();
                tableView.ExpandAllGroups();
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("E:Architect,E:Designer,E:Engineer", string.Join(",", events.OrderBy(e => e, StringComparer.Ordinal)),
                    "ExpandAllGroups must raise GroupExpanding once for each group it changed.");
                events.Clear();
                tableView.ExpandAllGroups();
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() => Verify.AreEqual(0, events.Count, "A bulk call that changes nothing must raise nothing."));
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a GroupExpanding handler that lazily adds members to the group still ends with the group expanded and showing them.")]
        public void VerifyGroupExpandingHandlerCanLazyLoadItems()
        {
            TableView tableView = null;
            ObservableCollection<ShapedPerson> items = null;

            RunOnUIThread.Execute(() =>
            {
                items = new ObservableCollection<ShapedPerson>(MakeShapedPeople());
                tableView = CreateGroupedTable(MakeShapingView(items, "Role").View);
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() => tableView.CollapseGroup("Designer"));

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                tableView.GroupExpanding += (s, e) => items.Add(new ShapedPerson("Zoe", "Designer", "Studio"));
                tableView.ExpandGroup("Designer");
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                VerifySequence(new[] { "#Designer", "Asha", "Ines", "Zoe", "#Engineer", "Diego", "Rafa", "Owen", "#Architect", "Mei" },
                    GetProjectedLabels(tableView, includeCount: false), "the group must expand and show the lazily added member");
                Verify.IsTrue(GetGroupInfoByKey(tableView, "Designer").IsExpanded, "The group must report expanded.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a throwing GroupExpanding handler's exception reaches ExpandGroup's caller, as Sorting's does: raised once, the group does not expand, and focus stays in the table; a throwing GroupCollapsed handler's exception reaches the caller after the group collapsed. (The automation peer's Expand posts the expansion to the DispatcherQueue, where a handler's exception fails fast, so it has no throwing row.)")]
        public void VerifyThrowingGroupHandlerPropagates()
        {
            TableView tableView = null;
            Exception escaped = null;
            var raised = 0;
            var throwing = true;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateGroupedTable();
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() => tableView.CollapseGroup("Designer"));

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(GetGroupHeader(tableView, 0).Focus(FocusState.Keyboard), "Precondition: the header takes focus.");
                tableView.GroupExpanding += (s, e) =>
                {
                    raised++;
                    if (throwing)
                    {
                        throw new InvalidOperationException("GroupExpanding handler fault");
                    }
                };
                try
                {
                    tableView.ExpandGroup("Designer");
                }
                catch (Exception e)
                {
                    escaped = e;
                }

                Verify.AreEqual(1, raised, "ExpandGroup must raise GroupExpanding synchronously.");
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsNotNull(escaped, "The handler's exception reaches the expand request's caller.");
                Verify.IsTrue(escaped?.Message.Contains("GroupExpanding handler fault") == true, $"It is the handler's exception: {escaped?.Message}");
                Verify.AreEqual(1, raised, "GroupExpanding must be raised exactly once.");
                var info = GetGroupInfoByKey(tableView, "Designer");
                Verify.IsNotNull(info, "The Designer header is realized.");
                Verify.IsFalse(info?.IsExpanded ?? true, "A throwing GroupExpanding stops the expansion.");
                var focused = FocusManager.GetFocusedElement(tableView.XamlRoot) as DependencyObject;
                var inTable = false;
                for (var current = focused; current != null; current = VisualTreeHelper.GetParent(current))
                {
                    inTable |= ReferenceEquals(current, tableView);
                }
                Verify.IsTrue(inTable, "Focus must stay inside the table.");

                throwing = false;
                tableView.ExpandAllGroups();
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                escaped = null;
                tableView.GroupCollapsed += (s, e) => throw new InvalidOperationException("GroupCollapsed handler fault");
                try
                {
                    tableView.CollapseGroup("Designer");
                }
                catch (Exception e)
                {
                    escaped = e;
                }
                Verify.IsNotNull(escaped, "The GroupCollapsed handler's exception reaches the caller.");
            });

            // The rows were rebuilt for the collapse; read the header once they are realized again.
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                var info = GetGroupInfoByKey(tableView, "Designer");
                Verify.IsNotNull(info, "The Designer header is realized after the collapse.");
                Verify.IsFalse(info?.IsExpanded ?? true, "The group collapsed before GroupCollapsed was raised.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a GroupExpanding handler that calls ExpandGroup on the same group is a no-op: one event, the group expanded, no recursion.")]
        [TestProperty("data:Route", "{Peer, ExpandGroup}")]
        public void VerifyGroupExpandingHandlerReexpandingSameGroupIsNoOp()
        {
            var route = ((string)TestContext.DataRow["Route"]).Trim();
            TableView tableView = null;
            var raised = 0;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateGroupedTable();
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() => tableView.CollapseGroup("Designer"));

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                tableView.GroupExpanding += (s, e) =>
                {
                    // Bounded so a broken guard fails the test instead of overflowing the stack.
                    if (++raised < 5)
                    {
                        tableView.ExpandGroup(e.GroupKey);
                    }
                };
                if (route == "Peer")
                {
                    GetExpandCollapseProvider(tableView, 0).Expand();
                }
                else
                {
                    tableView.ExpandGroup("Designer");
                }
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(1, raised, $"{route}: GroupExpanding must be raised once.");
                Verify.IsTrue(GetGroupInfoByKey(tableView, "Designer").IsExpanded, $"{route}: the group must be expanded.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a GroupExpanding handler that calls CollapseGroup on the same group cannot reverse the pinned direction: state and events stay consistent.")]
        public void VerifyGroupExpandingHandlerCollapsingSameGroupKeepsStateConsistent()
        {
            TableView tableView = null;
            var events = new List<string>();

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateGroupedTable();
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() => tableView.CollapseGroup("Designer"));

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                tableView.GroupCollapsed += (s, e) => events.Add("C:" + e.GroupKey);
                tableView.GroupExpanding += (s, e) =>
                {
                    events.Add("E:" + e.GroupKey);
                    tableView.CollapseGroup(e.GroupKey);
                };
                GetExpandCollapseProvider(tableView, 0).Expand();
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(1, events.Count(e => e.StartsWith("E:", StringComparison.Ordinal)), "GroupExpanding must be raised once.");
                var expanded = GetGroupInfoByKey(tableView, "Designer").IsExpanded;
                var lastWasCollapse = events.Last().StartsWith("C:", StringComparison.Ordinal);
                Verify.AreEqual(!lastWasCollapse, expanded, $"The final state must match the last event; events [{string.Join(", ", events)}].");
                Verify.AreEqual(expanded, GetProjectedLabels(tableView, includeCount: false).Contains("Asha"), "The projection must match the reported state.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a GroupExpanding handler that swaps ItemsSource to a source with the same keys does not apply the expansion to the new source's groups.")]
        public void VerifyGroupExpandingHandlerSwappingItemsSourceLeavesNewGroupsAlone()
        {
            TableView tableView = null;
            var events = 0;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateGroupedTable();
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() => tableView.CollapseGroup("Designer"));

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                var swapped = false;
                tableView.GroupExpanding += (s, e) =>
                {
                    events++;
                    if (!swapped)
                    {
                        swapped = true;
                        tableView.ItemsSource = MakeShapingView(MakeShapedPeople(), "Role").View;
                    }
                };
                tableView.GroupCollapsed += (s, e) => events++;
                tableView.ExpandGroup("Designer");
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(1, events, "Only the original GroupExpanding may be raised.");
                VerifySequence(new[] { "#Designer", "Asha", "Ines", "#Engineer", "Diego", "Rafa", "Owen", "#Architect", "Mei" },
                    GetProjectedLabels(tableView, includeCount: false), "the new source's groups must be in their default state");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a GroupCollapsed handler that swaps ItemsSource and focuses a column header keeps that focus: the collapsed header's focus restore, armed before the event, does not move focus to the same-key header of the new source.")]
        public void VerifyGroupCollapsedHandlerSwappingItemsSourceKeepsItsFocus()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateGroupedTable();
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            var headerFocused = false;
            RunOnUIThread.Execute(() =>
            {
                var swapped = false;
                tableView.GroupCollapsed += (s, e) =>
                {
                    if (swapped)
                    {
                        return;
                    }
                    swapped = true;
                    tableView.ItemsSource = MakeShapingView(MakeShapedPeople(), "Role").View;
                    headerFocused = ((Control)GetHeaderCell(tableView, 0)).Focus(FocusState.Keyboard);
                };
                Verify.IsTrue(GetGroupHeader(tableView, 0).Focus(FocusState.Keyboard), "Precondition: the group header takes keyboard focus.");
                GetExpandCollapseProvider(tableView, 0).Collapse();
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(headerFocused, "Precondition: the handler focused a column header.");
                var headerCell = GetHeaderCell(tableView, 0);
                var node = FocusManager.GetFocusedElement(tableView.XamlRoot) as DependencyObject;
                while (node != null && !(node is TableViewGroupHeader) && node != headerCell)
                {
                    node = Microsoft.UI.Xaml.Media.VisualTreeHelper.GetParent(node);
                }
                Verify.AreSame(headerCell, node, $"Focus stays on the column header the handler focused (now in {node?.GetType().Name ?? "(none)"}).");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a GroupExpanding handler that swaps ItemsSource and focuses a row of the new source keeps that focus: the superseded expansion's focus restore does not move it to the same-key header.")]
        public void VerifyGroupExpandingHandlerSwappingItemsSourceKeepsItsFocus()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateGroupedTable();
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() => tableView.CollapseGroup("Designer"));

            SettleLayout(tableView);

            var rowFocused = false;
            RunOnUIThread.Execute(() =>
            {
                var swapped = false;
                tableView.GroupExpanding += (s, e) =>
                {
                    if (swapped)
                    {
                        return;
                    }
                    swapped = true;
                    tableView.ItemsSource = MakeShapingView(MakeShapedPeople(), "Role").View;
                    tableView.UpdateLayout();
                    var index = GetProjectedLabels(tableView, includeCount: false).IndexOf("Diego");
                    rowFocused = GetRowsRepeater(tableView).TryGetElement(index) is TableViewRow row && row.Focus(FocusState.Programmatic);
                };
                Verify.IsTrue(GetGroupHeader(tableView, 0).Focus(FocusState.Keyboard), "Precondition: the header takes keyboard focus.");
                GetExpandCollapseProvider(tableView, 0).Expand();
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(rowFocused, "Precondition: the handler focused a row of the new source.");
                var node = FocusManager.GetFocusedElement(tableView.XamlRoot) as DependencyObject;
                while (node != null && !(node is TableViewRow) && !(node is TableViewGroupHeader))
                {
                    node = Microsoft.UI.Xaml.Media.VisualTreeHelper.GetParent(node);
                }
                Verify.IsTrue(node is TableViewRow, $"Focus stays on the row the handler focused (now on {node?.GetType().Name ?? "(none)"}).");
                Verify.AreEqual("Diego", Person(((TableViewRow)node).DataContext).Name);
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a GroupExpanding handler that swaps ItemsSource and then collapses and expands the same key on the new source leaves the new group expanded.")]
        public void VerifyExpandGroupOnSwappedSourceFromGroupExpandingHandler()
        {
            TableView tableView = null;
            var events = new List<string>();

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateGroupedTable();
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() => tableView.CollapseGroup("Designer"));

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                var swapped = false;
                tableView.GroupCollapsed += (s, e) => events.Add("C:" + e.GroupKey);
                tableView.GroupExpanding += (s, e) =>
                {
                    events.Add("E:" + e.GroupKey);
                    if (swapped)
                    {
                        return;
                    }

                    swapped = true;
                    tableView.ItemsSource = MakeShapingView(MakeShapedPeople(), "Role").View;
                    tableView.UpdateLayout();
                    // Same identity, new source: the re-entrancy guard for the old source must not drop these.
                    tableView.CollapseGroup("Designer");
                    tableView.ExpandGroup("Designer");
                };
                tableView.ExpandGroup("Designer");
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("E:Designer,C:Designer,E:Designer", string.Join(",", events),
                    "The new source's group must raise its own collapse and expand.");
                VerifySequence(new[] { "#Designer", "Asha", "Ines", "#Engineer", "Diego", "Rafa", "Owen", "#Architect", "Mei" },
                    GetProjectedLabels(tableView, includeCount: false), "the new source's group must end expanded");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies ExpandAllGroups with a GroupExpanding handler that regroups raises no event for groups whose state never changes.")]
        public void VerifyBulkExpandWithRegroupingHandlerRaisesOnlyForChangedGroups()
        {
            TableView tableView = null;
            CollectionViewSource source = null;
            var events = new List<string>();

            RunOnUIThread.Execute(() =>
            {
                source = MakeShapingView(MakeShapedPeople(), "Role");
                tableView = CreateGroupedTable(source.View);
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() => tableView.CollapseGroup("Designer"));

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                tableView.GroupExpanding += (s, e) =>
                {
                    events.Add("E:" + e.GroupKey);
                    source.Refresh();
                };
                tableView.GroupCollapsed += (s, e) => events.Add("C:" + e.GroupKey);
                tableView.ExpandAllGroups();
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("E:Designer", string.Join(",", events), "Only the collapsed group may raise an event, exactly once.");
                Verify.IsTrue(GetProjectedLabels(tableView, includeCount: false).Contains("Asha"), "Every group must end expanded.");
            });
        }

        #endregion

        #region 9.6 Selection across a regroup

        [TestMethod]
        [TestProperty("Description", "Verifies a regroup that moves the selected row into a later group keeps it selected without raising SelectionChanged.")]
        public void VerifySelectionSurvivesRegroupWhenKeyChanges()
        {
            TableView tableView = null;
            CollectionViewSource source = null;
            ShapedPerson ines = null;
            var changes = 0;

            RunOnUIThread.Execute(() =>
            {
                var people = MakeShapedPeople();
                ines = people.First(person => person.Name == "Ines");
                source = MakeShapingView(people, "Role");

                tableView = CreateGroupedTable(source.View);
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                tableView.Select(GetProjectedItems(tableView).IndexOf(ines));
                Verify.AreSame(ines, tableView.SelectedItem, "Precondition: Ines is selected.");

                // Designer is bucketed before Engineer, so the old group is refilled before the new one.
                ines.Role = "Engineer";
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                tableView.SelectionChanged += (s, e) => changes++;
                // A property edit is not a collection change; the app refreshes the view.
                source.Refresh();
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                VerifySequence(
                    new[] { "#Designer", "Asha", "#Engineer", "Diego", "Rafa", "Ines", "Owen", "#Architect", "Mei" },
                    GetProjectedLabels(tableView, includeCount: false),
                    "the regroup must move Ines into Engineer");
                Verify.AreSame(ines, tableView.SelectedItem, "The moved row must stay selected.");
                Verify.AreEqual(GetProjectedItems(tableView).IndexOf(ines), tableView.SelectedIndex,
                    "SelectedIndex must follow the row to its new position.");
                Verify.AreEqual(0, changes, "The selected item did not change, so no SelectionChanged may be raised.");
            });
        }

        #endregion

        #region Group objects: TableViewGroupInfo.Group, the group events' Group, ExpandGroup(group)

        [TestMethod]
        [TestProperty("Description", "Verifies TableViewGroupInfo.Group is the view's ICollectionViewGroup for the header, also through ICustomPropertyProvider, and GroupCollapsed reports the same object.")]
        public void VerifyGroupInfoGroupIsTheViewsGroup()
        {
            TableView tableView = null;
            ICollectionView view = null;
            var collapsed = new List<object>();

            RunOnUIThread.Execute(() =>
            {
                view = MakeShapingView(MakeShapedPeople(), "Role").View;
                tableView = CreateGroupedTable(view);
                tableView.GroupCollapsed += (s, e) => collapsed.Add(e.Group);
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(3, view.CollectionGroups.Count, "Precondition: three groups.");
                for (var i = 0; i < view.CollectionGroups.Count; i++)
                {
                    var info = GetGroupInfo(tableView, i);
                    Verify.IsTrue(view.CollectionGroups[i] is ICollectionViewGroup, $"Precondition: group {i} is an ICollectionViewGroup.");
                    Verify.AreSame(view.CollectionGroups[i], info.Group, $"Header {i} ('{info.Key}') must expose the view's group object.");
                    Verify.AreSame(info.Group, ((ICustomPropertyProvider)(object)info).GetCustomProperty("Group")?.GetValue(info), $"Header {i}: {{Binding Group}} reads the same object.");
                }

                tableView.CollapseGroup("Engineer");
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(1, collapsed.Count, "One GroupCollapsed.");
                Verify.AreSame(view.CollectionGroups[1], collapsed.FirstOrDefault(), "GroupCollapsed.Group must be the Engineer group object.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies ExpandGroup and CollapseGroup given a group object (TableViewGroupInfo.Group, or the TableViewGroupInfo itself) change exactly that subgroup when another subgroup has the same key, and the group events report it.")]
        public void VerifyExpandAndCollapseGroupByObjectTargetOneOfTwoSubgroupsWithOneKey()
        {
            TableView tableView = null;
            var events = new List<(string Kind, object Key, object Group)>();

            RunOnUIThread.Execute(() =>
            {
                var people = MakeShapedPeople();
                people.Add(new ShapedPerson("Zoe", "Designer", "Platform"));
                var cvs = MakeShapingView(people, "DepartmentName");
                cvs.GroupDescriptions.Add(new PropertyGroupDescription("Role"));
                tableView = CreateShapedTable(cvs.View);
                tableView.GroupExpanding += (s, e) => events.Add(("E", e.GroupKey, e.Group));
                tableView.GroupCollapsed += (s, e) => events.Add(("C", e.GroupKey, e.Group));
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            TableViewGroupInfo studioDesigner = null;
            TableViewGroupInfo platformDesigner = null;
            RunOnUIThread.Execute(() =>
            {
                VerifySequence(new[] { "#Studio", "#Designer", "Asha", "Ines", "#Platform", "#Engineer", "Diego", "Rafa", "Owen", "#Designer", "Zoe", "#Research", "#Architect", "Mei" },
                    GetProjectedLabels(tableView, includeCount: false), "precondition: Designer is a subgroup of Studio and of Platform");
                studioDesigner = GetGroupInfo(tableView, 1);
                platformDesigner = GetGroupInfo(tableView, 4);
                Verify.IsNotNull(platformDesigner.Group, "A subgroup header exposes its group object.");
                Verify.AreNotSame(studioDesigner.Group, platformDesigner.Group, "Precondition: two distinct Designer subgroups.");
                Verify.AreEqual(1, platformDesigner.Level, "Precondition: a subgroup.");

                tableView.CollapseGroup(platformDesigner.Group);
            });

            SettleLayout(tableView);

            object platformDesignerGroup = null;
            RunOnUIThread.Execute(() =>
            {
                VerifySequence(new[] { "#Studio", "#Designer", "Asha", "Ines", "#Platform", "#Engineer", "Diego", "Rafa", "Owen", "#Designer", "#Research", "#Architect", "Mei" },
                    GetProjectedLabels(tableView, includeCount: false), "only Platform's Designer subgroup collapses");
                Verify.AreEqual(1, events.Count, "One event.");
                Verify.AreEqual("C", events[0].Kind, "GroupCollapsed.");
                Verify.AreEqual("Designer", events[0].Key as string, "GroupCollapsed.GroupKey.");
                Verify.AreSame(platformDesigner.Group, events[0].Group, "GroupCollapsed.Group is the subgroup that collapsed.");
                platformDesignerGroup = platformDesigner.Group;
                events.Clear();

                // The projection itself names its group too.
                tableView.ExpandGroup(GetGroupInfo(tableView, 4));
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(GetProjectedLabels(tableView, includeCount: false).Contains("Zoe"), "Platform's Designer subgroup expands again.");
                Verify.AreEqual(1, events.Count, "One event.");
                Verify.AreEqual("E", events[0].Kind, "GroupExpanding.");
                Verify.AreSame(platformDesignerGroup, events[0].Group, "GroupExpanding.Group is the subgroup that expands.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies CollapseGroup given a subgroup's group object collapses that subgroup when a top-level group has the same key, which CollapseGroup(key) would collapse instead.")]
        public void VerifyCollapseGroupBySubgroupObjectWhenATopLevelGroupHasItsKey()
        {
            TableView tableView = null;
            var collapsed = new List<object>();

            RunOnUIThread.Execute(() =>
            {
                var people = new List<ShapedPerson>
                {
                    new ShapedPerson("Asha", "Designer", "Studio"),
                    new ShapedPerson("Ines", "Designer", "Studio"),
                    new ShapedPerson("Kai", "Engineer", "Designer"),
                };
                var cvs = MakeShapingView(people, "DepartmentName");
                cvs.GroupDescriptions.Add(new PropertyGroupDescription("Role"));
                tableView = CreateShapedTable(cvs.View);
                tableView.GroupCollapsed += (s, e) => collapsed.Add(e.Group);
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            object subgroup = null;
            RunOnUIThread.Execute(() =>
            {
                VerifySequence(new[] { "#Studio", "#Designer", "Asha", "Ines", "#Designer", "#Engineer", "Kai" },
                    GetProjectedLabels(tableView, includeCount: false), "precondition: a Designer subgroup and a Designer department");
                Verify.AreEqual(1, GetGroupInfo(tableView, 1).Level, "Precondition: header 1 is the subgroup.");
                subgroup = GetGroupInfo(tableView, 1).Group;
                tableView.CollapseGroup(subgroup);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                VerifySequence(new[] { "#Studio", "#Designer", "#Designer", "#Engineer", "Kai" },
                    GetProjectedLabels(tableView, includeCount: false), "the subgroup collapses, not the top-level group with its key");
                Verify.AreEqual(1, collapsed.Count, "One GroupCollapsed.");
                Verify.AreSame(subgroup, collapsed.FirstOrDefault(), "GroupCollapsed.Group is the subgroup.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies ExpandGroup and CollapseGroup given a group object the view replaced (Refresh) do nothing and raise no event.")]
        public void VerifyStaleGroupObjectIsNoOp()
        {
            TableView tableView = null;
            ICollectionView view = null;
            var events = 0;

            RunOnUIThread.Execute(() =>
            {
                view = MakeShapingView(MakeShapedPeople(), "Role").View;
                tableView = CreateGroupedTable(view);
                tableView.GroupExpanding += (s, e) => events++;
                tableView.GroupCollapsed += (s, e) => events++;
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            object stale = null;
            RunOnUIThread.Execute(() =>
            {
                stale = GetGroupInfo(tableView, 0).Group;
                ((ICollectionViewShaping)view).Refresh();
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsNotNull(stale, "Precondition: the header exposed its group.");
                Verify.AreNotSame(stale, view.CollectionGroups[0], "Precondition: Refresh replaced the group objects.");
                Verify.AreSame(view.CollectionGroups[0], GetGroupInfo(tableView, 0).Group, "The header now exposes the new group object.");
                tableView.CollapseGroup(stale);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(0, events, "A stale group object changes nothing.");
                VerifySequence(new[] { "#Designer", "Asha", "Ines", "#Engineer", "Diego", "Rafa", "Owen", "#Architect", "Mei" },
                    GetProjectedLabels(tableView, includeCount: false), "every group stays expanded");
            });
        }

        #endregion

        #region StartBringItemIntoView(Object)

        // Short, so a row near the end needs a scroll: Department, then Role.
        private static TableView CreateShortNestedTable(List<ShapedPerson> people)
        {
            var cvs = MakeShapingView(people, "DepartmentName");
            cvs.GroupDescriptions.Add(new PropertyGroupDescription("Role"));
            return CreateTableView(cvs.View, headers: new[] { "Name", "Role" }, width: 500, height: 150);
        }

        private static bool IsRowInViewport(TableView tableView, object item)
        {
            var index = tableView.IndexOf(item);
            var row = index < 0 ? null : GetRowsRepeater(tableView).TryGetElement(index) as FrameworkElement;
            if (row == null)
            {
                return false;
            }

            var scroller = GetBodyScroller(tableView);
            var top = row.TransformToVisual(scroller).TransformPoint(new global::Windows.Foundation.Point(0.0, 0.0)).Y;
            return top >= -0.5 && top + row.ActualHeight <= scroller.ViewportHeight + 0.5;
        }

        [TestMethod]
        [TestProperty("Description", "Verifies StartBringItemIntoView(item) for an item inside a collapsed subgroup of a collapsed group expands both, outermost first, raising GroupExpanding for each, and brings the item's row into view.")]
        public void VerifyStartBringItemIntoViewExpandsCollapsedAncestors()
        {
            TableView tableView = null;
            List<ShapedPerson> people = null;
            var events = new List<string>();
            var groups = new List<object>();

            RunOnUIThread.Execute(() =>
            {
                people = MakeShapedPeople();
                tableView = CreateShortNestedTable(people);
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            object platform = null;
            object engineer = null;
            RunOnUIThread.Execute(() =>
            {
                // Groups: Studio, Platform, Research. A top-level group's Group is the group of its subgroups.
                var view = (ICollectionView)tableView.ItemsSource;
                platform = view.CollectionGroups[1];
                engineer = ((ICollectionViewGroup)((ICollectionViewGroup)platform).Group).GroupItems[0];
                tableView.CollapseGroup("Engineer");
                tableView.CollapseGroup("Platform");
            });

            SettleLayout(tableView);

            var rafa = people.First(p => p.Name == "Rafa");
            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(-1, tableView.IndexOf(rafa), "Precondition: Rafa is hidden under collapsed groups.");
                tableView.GroupExpanding += (s, e) => { events.Add("E:" + e.GroupKey); groups.Add(e.Group); };
                tableView.GroupCollapsed += (s, e) => events.Add("C:" + e.GroupKey);
                tableView.StartBringItemIntoView(rafa, null);
                Verify.AreEqual("E:Platform,E:Engineer", string.Join(",", events), "The collapsed groups expand outermost first, synchronously.");
            });

            SettleLayout(tableView);
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(2, groups.Count, "Two GroupExpanding.");
                Verify.AreSame(platform, groups.FirstOrDefault(), "The first GroupExpanding is Platform's.");
                Verify.AreSame(engineer, groups.LastOrDefault(), "The second is Platform's Engineer subgroup.");
                Verify.IsTrue(tableView.IndexOf(rafa) > 0, "Rafa is displayed.");
                Verify.IsTrue(GetBodyScroller(tableView).VerticalOffset > 0, "Precondition: the row needed a scroll.");
                Verify.IsTrue(IsRowInViewport(tableView, rafa), "Rafa's row is realized and in view.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies StartBringItemIntoView(item) for an item the view does not show (filtered out, or never in the source) or null does nothing: no group expands, no event, no scroll.")]
        public void VerifyStartBringItemIntoViewForItemNotInViewIsNoOp()
        {
            TableView tableView = null;
            List<ShapedPerson> people = null;
            var events = 0;

            RunOnUIThread.Execute(() =>
            {
                people = MakeShapedPeople();
                var cvs = MakeShapingView(people, "DepartmentName");
                cvs.GroupDescriptions.Add(new PropertyGroupDescription("Role"));
                ((ICollectionViewShaping)cvs.View).Filter = item => ((ShapedPerson)item).Name != "Owen";
                tableView = CreateTableView(cvs.View, headers: new[] { "Name", "Role" }, width: 500, height: 150);
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                tableView.CollapseAllGroups();
                tableView.GroupExpanding += (s, e) => events++;
                tableView.GroupCollapsed += (s, e) => events++;
                tableView.StartBringItemIntoView(people.First(p => p.Name == "Owen"), null);
                tableView.StartBringItemIntoView(new ShapedPerson("Nobody", "Engineer", "Platform"), null);
                tableView.StartBringItemIntoView(null, null);
            });

            SettleLayout(tableView);
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(0, events, "No group expands for an item the view does not show.");
                Verify.AreEqual(3, GetProjectedCount(tableView), "Every group stays collapsed: three headers.");
                Verify.AreEqual(0.0, GetBodyScroller(tableView).VerticalOffset, "Nothing scrolls.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a GroupExpanding handler that replaces ItemsSource during StartBringItemIntoView(item) stops the request: no crash, the remaining groups are not expanded in the new source, and the new rows are not scrolled to the item.")]
        public void VerifyStartBringItemIntoViewStopsWhenGroupExpandingHandlerSwapsItemsSource()
        {
            TableView tableView = null;
            List<ShapedPerson> people = null;
            var events = 0;

            RunOnUIThread.Execute(() =>
            {
                people = MakeShapedPeople();
                tableView = CreateShortNestedTable(people);
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                tableView.CollapseGroup("Engineer");
                tableView.CollapseGroup("Platform");
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                tableView.GroupExpanding += (s, e) =>
                {
                    if (events++ == 0)
                    {
                        // The same people, so a stale request would still find the item in the new rows.
                        tableView.ItemsSource = MakeShapingView(people, "Role").View;
                    }
                };
                tableView.StartBringItemIntoView(people.First(p => p.Name == "Owen"), null);
            });

            SettleLayout(tableView);
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(1, events, "Only the first GroupExpanding is raised; the request stops with the swap.");
                Verify.AreEqual(9, GetProjectedCount(tableView), "The new source shows its own default state: three expanded groups over six rows.");
                Verify.AreEqual(0.0, GetBodyScroller(tableView).VerticalOffset, "The new rows are not scrolled to the item.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a later StartBringItemIntoView(item) that is a no-op (null, or an item the view does not show) still supersedes a pending request: nothing scrolls.")]
        public void VerifyNoOpStartBringItemIntoViewSupersedesAPendingRequest()
        {
            TableView tableView = null;
            List<ShapedPerson> people = null;

            RunOnUIThread.Execute(() =>
            {
                people = MakeShapedPeople();
                tableView = CreateShortNestedTable(people);
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                tableView.StartBringItemIntoView(people.First(p => p.Name == "Mei"), null);
                tableView.StartBringItemIntoView(null, null);
            });

            SettleLayout(tableView);
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
                Verify.AreEqual(0.0, GetBodyScroller(tableView).VerticalOffset, "The superseded request must not scroll."));
        }

        [TestMethod]
        [TestProperty("Description", "Verifies StartBringItemIntoView(item) called from the GroupExpanding handler of the item's outer group expands the inner group only after the outer one, and brings the item into view.")]
        public void VerifyStartBringItemIntoViewFromGroupExpandingHandlerExpandsOutermostFirst()
        {
            TableView tableView = null;
            List<ShapedPerson> people = null;
            var events = new List<string>();

            RunOnUIThread.Execute(() =>
            {
                people = MakeShapedPeople();
                tableView = CreateShortNestedTable(people);
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                tableView.CollapseGroup("Engineer");
                tableView.CollapseGroup("Platform");
            });

            SettleLayout(tableView);

            var rafa = people.First(p => p.Name == "Rafa");
            RunOnUIThread.Execute(() =>
            {
                var inPlatformHandler = false;
                tableView.GroupExpanding += (s, e) =>
                {
                    events.Add((inPlatformHandler ? "nested " : "") + e.GroupKey);
                    if ((string)e.GroupKey == "Platform")
                    {
                        inPlatformHandler = true;
                        tableView.StartBringItemIntoView(rafa, null);
                        inPlatformHandler = false;
                    }
                };
                tableView.ExpandGroup("Platform");
            });

            SettleLayout(tableView);
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual("Platform,Engineer", string.Join(",", events), "Engineer expands after Platform, not inside Platform's handler.");
                Verify.IsTrue(IsRowInViewport(tableView, rafa), "Rafa's row is realized and in view.");
            });
        }

        #endregion

        #region Initial group expansion

        [TestMethod]
        [TestProperty("Description", "Verifies SetInitialGroupExpansionByKey collapses one group on the first projection, leaves the others expanded and raises no group event.")]
        public void VerifyInitialGroupExpansionCollapsesGroupOnFirstProjection()
        {
            TableView tableView = null;
            var events = new List<string>();

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateGroupedTable();
                tableView.GroupExpanding += (s, e) => events.Add("E:" + e.GroupKey);
                tableView.GroupCollapsed += (s, e) => events.Add("C:" + e.GroupKey);
                tableView.SetInitialGroupExpansionByKey("Engineer", false);
                var people = MakeShapedPeople();
                tableView.ItemsSource = MakeShapingView(people, "Role").View;

                // Before any layout or dispatcher turn, the rows the assignment built hold the initial state:
                // Designer (0), Asha (1), Ines (2), Engineer (3, collapsed), Architect (4), Mei (5).
                Verify.AreEqual(1, tableView.IndexOf(people.First(p => p.Name == "Asha")), "Before layout: Asha follows the Designer header.");
                Verify.AreEqual(-1, tableView.IndexOf(people.First(p => p.Name == "Diego")), "Before layout: Engineer's rows are not shown.");
                Verify.AreEqual(5, tableView.IndexOf(people.First(p => p.Name == "Mei")), "Before layout: Mei follows the Engineer and Architect headers.");
                Verify.AreEqual(0, events.Count, "Before layout: no group event.");
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                VerifySequence(new[] { "#Designer", "Asha", "Ines", "#Engineer", "#Architect", "Mei" },
                    GetProjectedLabels(tableView, includeCount: false), "only Engineer starts collapsed");
                Verify.IsFalse(GetGroupInfoByKey(tableView, "Engineer").IsExpanded, "Engineer must report collapsed.");
                Verify.IsTrue(GetGroupInfoByKey(tableView, "Designer").IsExpanded, "Designer keeps the default.");
                Verify.AreEqual(0, events.Count, "The initial state must raise no GroupExpanding or GroupCollapsed.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies an initial expansion entry applies to a group that first appears after the source is set.")]
        public void VerifyInitialGroupExpansionAppliesToGroupAddedLater()
        {
            TableView tableView = null;
            ObservableCollection<ShapedPerson> items = null;
            var events = new List<string>();

            RunOnUIThread.Execute(() =>
            {
                items = new ObservableCollection<ShapedPerson>(MakeShapedPeople().Where(p => p.Name != "Mei"));
                tableView = CreateGroupedTable();
                tableView.GroupExpanding += (s, e) => events.Add("E:" + e.GroupKey);
                tableView.GroupCollapsed += (s, e) => events.Add("C:" + e.GroupKey);
                tableView.SetInitialGroupExpansionByKey("Architect", false);
                tableView.ItemsSource = MakeShapingView(items, "Role").View;
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                VerifySequence(new[] { "#Designer", "Asha", "Ines", "#Engineer", "Diego", "Rafa", "Owen" },
                    GetProjectedLabels(tableView, includeCount: false), "precondition: no Architect group yet");
                items.Add(new ShapedPerson("Mei", "Architect", "Platform"));
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                VerifySequence(new[] { "#Designer", "Asha", "Ines", "#Engineer", "Diego", "Rafa", "Owen", "#Architect" },
                    GetProjectedLabels(tableView, includeCount: false), "the Architect group must appear collapsed");
                Verify.AreEqual(0, events.Count, "The initial state must raise no GroupExpanding or GroupCollapsed.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies initial expansion entries apply again to the groups of a new ItemsSource.")]
        public void VerifyInitialGroupExpansionAppliesToNewItemsSource()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateGroupedTable();
                tableView.SetInitialGroupExpansionByKey("Engineer", false);
                tableView.ItemsSource = MakeShapingView(MakeShapedPeople(), "Role").View;
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsFalse(GetProjectedLabels(tableView, includeCount: false).Contains("Diego"), "precondition: Engineer starts collapsed");
                tableView.ExpandGroup("Engineer");
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(GetProjectedLabels(tableView, includeCount: false).Contains("Diego"), "ExpandGroup must expand Engineer.");
                tableView.ItemsSource = MakeShapingView(MakeShapedPeople(), "Role").View;
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                VerifySequence(new[] { "#Designer", "Asha", "Ines", "#Engineer", "#Architect", "Mei" },
                    GetProjectedLabels(tableView, includeCount: false), "the new source's Engineer group must start collapsed again");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies ExpandGroup and the bulk methods supersede initial expansion entries.")]
        public void VerifyExplicitRequestsSupersedeInitialGroupExpansion()
        {
            TableView tableView = null;
            ObservableCollection<ShapedPerson> items = null;

            RunOnUIThread.Execute(() =>
            {
                items = new ObservableCollection<ShapedPerson>(MakeShapedPeople());
                tableView = CreateGroupedTable();
                tableView.SetInitialGroupExpansionByKey("Engineer", false);
                tableView.ItemsSource = MakeShapingView(items, "Role").View;
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() => tableView.ExpandGroup("Engineer"));

            SettleLayout(tableView);

            RunOnUIThread.Execute(() => items.Add(new ShapedPerson("Kai", "Engineer", "Platform")));

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(GetGroupInfoByKey(tableView, "Engineer").IsExpanded, "ExpandGroup must win over the entry across a rebuild.");
                Verify.IsTrue(GetProjectedLabels(tableView, includeCount: false).Contains("Kai"), "Engineer must show its new member.");
            });

            RunOnUIThread.Execute(() =>
            {
                items = new ObservableCollection<ShapedPerson>(MakeShapedPeople().Where(p => p.Name != "Mei"));
                tableView.SetInitialGroupExpansionByKey("Architect", false);
                tableView.ItemsSource = MakeShapingView(items, "Role").View;
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() => tableView.CollapseAllGroups());

            SettleLayout(tableView);

            RunOnUIThread.Execute(() => tableView.ExpandAllGroups());

            SettleLayout(tableView);

            RunOnUIThread.Execute(() => items.Add(new ShapedPerson("Mei", "Architect", "Platform")));

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(GetProjectedLabels(tableView, includeCount: false).Contains("Mei"),
                    "After the bulk methods, a new Architect group takes the bulk state, not the entry.");
                Verify.IsTrue(GetGroupInfoByKey(tableView, "Architect").IsExpanded, "Architect must report expanded.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies SetInitialGroupExpansionByKey does not change a group that is already shown.")]
        public void VerifyInitialGroupExpansionDoesNotChangeExistingGroup()
        {
            TableView tableView = null;
            ObservableCollection<ShapedPerson> items = null;
            var events = new List<string>();

            RunOnUIThread.Execute(() =>
            {
                items = new ObservableCollection<ShapedPerson>(MakeShapedPeople());
                tableView = CreateGroupedTable(MakeShapingView(items, "Role").View);
                tableView.GroupExpanding += (s, e) => events.Add("E:" + e.GroupKey);
                tableView.GroupCollapsed += (s, e) => events.Add("C:" + e.GroupKey);
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                tableView.SetInitialGroupExpansionByKey("Designer", false);
                items.Add(new ShapedPerson("Zoe", "Designer", "Studio"));
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(GetGroupInfoByKey(tableView, "Designer").IsExpanded, "A group already shown must keep its state.");
                Verify.IsTrue(GetProjectedLabels(tableView, includeCount: false).Contains("Zoe"), "Designer must show its new member.");
                Verify.AreEqual(0, events.Count, "No group event may be raised.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies ClearInitialGroupExpansion restores the default expansion for groups that appear afterwards.")]
        public void VerifyClearInitialGroupExpansionRestoresDefault()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateGroupedTable();
                tableView.SetInitialGroupExpansionByKey("Engineer", false);
                tableView.SetInitialGroupExpansionByKey("Designer", false);
                tableView.ClearInitialGroupExpansion();
                tableView.ItemsSource = MakeShapingView(MakeShapedPeople(), "Role").View;
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                VerifySequence(new[] { "#Designer", "Asha", "Ines", "#Engineer", "Diego", "Rafa", "Owen", "#Architect", "Mei" },
                    GetProjectedLabels(tableView, includeCount: false), "every group must take the default state");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies entries cleared or set by app code the view runs while the ItemsSource is adopted (a group getter) apply to the first projection.")]
        public void VerifyInitialGroupExpansionChangedDuringAdoptionApplies()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                var people = MakeShapedPeople().Cast<object>().ToList();
                var roles = new AppObservableVector<object>();
                var reads = 0;
                foreach (var role in people.GroupBy(person => ((ShapedPerson)person).Role))
                {
                    var group = new HookedAppViewGroup(role.Key, role);
                    if (role.Key == "Engineer")
                    {
                        group.OnGroupItemsRead = () =>
                        {
                            if (reads++ == 0)
                            {
                                tableView.ClearInitialGroupExpansion();
                                tableView.SetInitialGroupExpansionByKey("Architect", false);
                            }
                        };
                    }
                    roles.Add(group);
                }

                tableView = CreateGroupedTable();
                tableView.SetInitialGroupExpansionByKey("Engineer", false);
                tableView.ItemsSource = new AppCollectionView(people, roles);

                Verify.IsTrue(reads > 0, "Precondition: the group getter ran while the ItemsSource was adopted.");
                Verify.IsTrue(tableView.IndexOf(people.First(p => ((ShapedPerson)p).Name == "Diego")) >= 0,
                    "The entry cleared during the adoption must not collapse Engineer.");
                Verify.AreEqual(-1, tableView.IndexOf(people.First(p => ((ShapedPerson)p).Name == "Mei")),
                    "The entry set during the adoption must collapse Architect.");
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                VerifySequence(new[] { "#Designer", "Asha", "Ines", "#Engineer", "Diego", "Rafa", "Owen", "#Architect" },
                    GetProjectedLabels(tableView, includeCount: false), "the entries current during the first build apply");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies an entry for a subgroup hidden under a collapsed group applies when its header is first shown.")]
        public void VerifyInitialGroupExpansionAppliesToSubgroupShownLater()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                // Studio > Designer, Platform > Engineer, Research > Architect.
                var cvs = MakeShapingView(MakeShapedPeople(), "DepartmentName");
                cvs.GroupDescriptions.Add(new PropertyGroupDescription("Role"));
                tableView = CreateGroupedTable();
                tableView.SetInitialGroupExpansionByKey("Research", false);
                tableView.ItemsSource = cvs.View;
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                var labels = GetProjectedLabels(tableView, includeCount: false);
                Verify.IsTrue(labels.Contains("#Research"), "Precondition: the Research header is shown.");
                Verify.IsFalse(labels.Contains("#Architect"), "Precondition: the Architect subgroup is hidden under collapsed Research.");
                tableView.SetInitialGroupExpansionByKey("Architect", false);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() => tableView.ExpandGroup("Research"));

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                var labels = GetProjectedLabels(tableView, includeCount: false);
                Verify.IsTrue(labels.Contains("#Architect"), "Expanding Research shows the Architect subgroup header.");
                Verify.IsFalse(labels.Contains("Mei"), "The Architect subgroup, shown for the first time, takes its initial state.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a bulk request made in a GroupExpanding handler (deferred) stops initial expansion entries at once: a group added before the queued request runs is not collapsed by its entry.")]
        public void VerifyDeferredBulkRequestSuppressesInitialGroupExpansion()
        {
            TableView tableView = null;
            ObservableCollection<ShapedPerson> items = null;
            var expanding = new List<string>();
            var handled = false;

            RunOnUIThread.Execute(() =>
            {
                items = new ObservableCollection<ShapedPerson>(MakeShapedPeople().Where(p => p.Name != "Mei"));
                tableView = CreateGroupedTable();
                tableView.SetInitialGroupExpansionByKey("Engineer", false);
                tableView.SetInitialGroupExpansionByKey("Architect", false);
                tableView.ItemsSource = MakeShapingView(items, "Role").View;
                tableView.GroupExpanding += (s, e) =>
                {
                    expanding.Add("" + e.GroupKey);
                    if (!handled)
                    {
                        handled = true;
                        tableView.ExpandAllGroups();
                        items.Add(new ShapedPerson("Mei", "Architect", "Research"));
                    }
                };
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() => tableView.ExpandGroup("Engineer"));

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(handled, "Precondition: the GroupExpanding handler ran.");
                Verify.IsFalse(expanding.Contains("Architect"),
                    "Architect must not start collapsed from its entry and then be expanded by the queued bulk request.");
                Verify.IsTrue(GetProjectedLabels(tableView, includeCount: false).Contains("Mei"), "Architect ends expanded.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies ExpandGroup for a subgroup hidden under a collapsed group, which changes nothing, still wins over its initial expansion entry when its header is first shown.")]
        public void VerifyExplicitRequestForHiddenSubgroupSupersedesInitialGroupExpansion()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                // Studio > Designer, Platform > Engineer, Research > Architect.
                var cvs = MakeShapingView(MakeShapedPeople(), "DepartmentName");
                cvs.GroupDescriptions.Add(new PropertyGroupDescription("Role"));
                tableView = CreateGroupedTable();
                tableView.SetInitialGroupExpansionByKey("Research", false);
                tableView.SetInitialGroupExpansionByKey("Architect", false);
                tableView.ItemsSource = cvs.View;
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsFalse(GetProjectedLabels(tableView, includeCount: false).Contains("#Architect"), "Precondition: Architect is hidden under collapsed Research.");
                tableView.ExpandGroup("Architect");
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() => tableView.ExpandGroup("Research"));

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                var labels = GetProjectedLabels(tableView, includeCount: false);
                Verify.IsTrue(labels.Contains("#Architect"), "Expanding Research shows the Architect header.");
                Verify.IsTrue(labels.Contains("Mei"), "The explicit ExpandGroup(Architect) wins over its entry on first reveal.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a hidden subgroup that moves to another identity when a sibling with the same key is removed under a collapsed group still takes its initial expansion entry when its header is first shown.")]
        public void VerifyInitialGroupExpansionAppliesAfterHiddenDuplicateSubgroupRemoved()
        {
            TableView tableView = null;
            AppViewGroup platform = null;
            AppViewGroup firstSenior = null;

            RunOnUIThread.Execute(() =>
            {
                var people = MakeShapedPeople(); // Asha, Diego, Mei, Rafa, Ines, Owen
                platform = new AppViewGroup { Group = "Platform" };
                firstSenior = AppViewGroup.WithItems("Senior", new object[] { people[1] });
                platform.GroupItems.Add(firstSenior);
                platform.GroupItems.Add(AppViewGroup.WithItems("Senior", new object[] { people[3] }));
                var groups = new AppObservableVector<object>();
                groups.Add(platform);
                tableView = CreateGroupedTable();
                tableView.SetInitialGroupExpansionByKey("Platform", false);
                tableView.SetInitialGroupExpansionByKey("Senior", false);
                tableView.ItemsSource = new AppCollectionView(people.Cast<object>(), groups);
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                VerifySequence(new[] { "#Platform" }, GetProjectedLabels(tableView, includeCount: false), "precondition: both Senior subgroups are hidden");
                platform.GroupItems.Remove(firstSenior);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() => tableView.ExpandGroup("Platform"));

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                VerifySequence(new[] { "#Platform", "#Senior" }, GetProjectedLabels(tableView, includeCount: false),
                    "the remaining Senior subgroup, shown for the first time, takes its initial state");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a bulk request made while the source is not grouped yet stops initial expansion entries when the same view starts grouping.")]
        public void VerifyBulkRequestBeforeGroupingSuppressesInitialGroupExpansion()
        {
            TableView tableView = null;
            CollectionViewSource cvs = null;

            RunOnUIThread.Execute(() =>
            {
                cvs = MakeShapingView(MakeShapedPeople());
                tableView = CreateGroupedTable();
                tableView.SetInitialGroupExpansionByKey("Engineer", false);
                tableView.ItemsSource = cvs.View;
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsFalse(GetProjectedLabels(tableView, includeCount: false).Any(label => label.StartsWith("#", StringComparison.Ordinal)), "Precondition: flat rows.");
                tableView.ExpandAllGroups();
                cvs.GroupDescriptions.Add(new PropertyGroupDescription("Role"));
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                var labels = GetProjectedLabels(tableView, includeCount: false);
                Verify.IsTrue(labels.Contains("#Engineer"), "Precondition: the view is grouped.");
                Verify.IsTrue(labels.Contains("Diego"), "After a bulk request, Engineer takes the default state, not its entry.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies ExpandGroup for a hidden subgroup made inside a TableView layout callback (posted) wins over the subgroup's disagreeing initial expansion entry when its header is first shown before the posted request runs: whether the entry was set before or after the request, also for a key named through its Key property, which is not read inside layout.")]
        public void VerifyExplicitRequestDeferredDuringLayoutSupersedesInitialGroupExpansion()
        {
            VerifyDeferredRequestForFirstShownSubgroup(expand: true);
        }

        [TestMethod]
        [TestProperty("Description", "Verifies CollapseGroup for a hidden subgroup made inside a TableView layout callback (posted) lets the subgroup's agreeing initial expansion entry apply when its header is first shown before the posted request runs, so it is not shown expanded and then collapsed: whether the entry was set before or after the request, also for a key named through its Key property.")]
        public void VerifyDeferredRequestAgreeingWithInitialGroupExpansionKeepsEntry()
        {
            VerifyDeferredRequestForFirstShownSubgroup(expand: false);
        }

        [TestMethod]
        [TestProperty("Description", "Verifies ExpandGroup with a group object made inside a TableView layout callback (posted) wins over a disagreeing initial expansion entry when the group's header is first shown before the posted request runs, also after the group moved to another identity (a sibling with the same key left).")]
        public void VerifyDeferredGroupObjectRequestFollowsItsGroupAcrossIdentities()
        {
            TableView tableView = null;
            InitialExpansionLayoutHookColumn column = null;
            AppViewGroup platform = null;
            AppViewGroup firstSenior = null;
            AppViewGroup secondSenior = null;
            object asha = null;
            object rafa = null;
            var events = new List<string>();
            var eventsBeforeReveal = 0;

            RunOnUIThread.Execute(() =>
            {
                var people = MakeShapedPeople(); // Asha, Diego, Mei, Rafa, Ines, Owen
                asha = people[0];
                rafa = people[3];
                // Studio > Lead (Asha) is shown; Platform > Senior (Diego), Senior (Rafa) are hidden under collapsed Platform.
                var studio = new AppViewGroup { Group = "Studio" };
                studio.GroupItems.Add(AppViewGroup.WithItems("Lead", new object[] { asha }));
                platform = new AppViewGroup { Group = "Platform" };
                firstSenior = AppViewGroup.WithItems("Senior", new object[] { people[1] });
                secondSenior = AppViewGroup.WithItems("Senior", new object[] { rafa });
                platform.GroupItems.Add(firstSenior);
                platform.GroupItems.Add(secondSenior);
                var groups = new AppObservableVector<object>();
                groups.Add(studio);
                groups.Add(platform);
                column = new InitialExpansionLayoutHookColumn { Header = "L", Width = new GridLength(80) };
                tableView = CreateGroupedTable();
                tableView.Columns.Add(column);
                tableView.SetInitialGroupExpansionByKey("Platform", false);
                tableView.SetInitialGroupExpansionByKey("Senior", false);
                tableView.ItemsSource = new AppCollectionView(people.Cast<object>(), groups);
                tableView.GroupExpanding += (s, e) => events.Add("expanding:" + e.GroupKey);
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(-1, tableView.IndexOf(rafa), "Precondition: both Senior subgroups are hidden under collapsed Platform.");
                var rows = GetRealizedRows(tableView);
                Verify.IsGreaterThan(rows.Count, 0, "Precondition: a row is realized.");

                var ran = false;
                var posted = false;
                column.OnNextMeasure = () =>
                {
                    ran = true;
                    var ashaIndex = tableView.IndexOf(asha);
                    tableView.CollapseGroup("Lead");
                    posted = ashaIndex >= 0 && tableView.IndexOf(asha) == ashaIndex;
                    tableView.ExpandGroup(secondSenior);
                };
                ((FrameworkElement)GetCellContent(GetRowCell(rows[0], 2))).InvalidateMeasure();
                // The row too, so the cell is measured from inside the row's measure: a TableView layout callback.
                rows[0].InvalidateMeasure();
                tableView.UpdateLayout();
                Verify.IsTrue(ran, "Precondition: the requests ran inside a cell's measure.");
                Verify.IsTrue(posted, "Precondition: the requests were posted (Lead still expanded right after CollapseGroup).");

                // Before the posted request runs, the first Senior leaves, so the second takes its identity and is the only
                // Senior (the one the entry names); then Platform expands and shows it for the first time.
                platform.GroupItems.Remove(firstSenior);
                eventsBeforeReveal = events.Count;
                tableView.ExpandGroup("Platform");
                Verify.IsTrue(tableView.IndexOf(rafa) >= 0, "The posted ExpandGroup(group object) wins over the disagreeing entry on first reveal.");
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsFalse(events.Skip(eventsBeforeReveal).Contains("expanding:Senior"), "The posted request did not change Senior again.");
                Verify.IsTrue(tableView.IndexOf(rafa) >= 0, "Senior stays expanded.");
                Verify.AreEqual(-1, tableView.IndexOf(asha), "The posted CollapseGroup(Lead) ran.");
            });
        }

        // Architect, hidden under collapsed Research, has the entry Architect=false. ExpandGroup/CollapseGroup(Architect) is
        // made inside a TableView layout callback (posted), the entry is set before or after it, and Research expands before
        // the posted request runs, which shows Architect's header for the first time.
        private void VerifyDeferredRequestForFirstShownSubgroup(bool expand)
        {
            foreach (var keyThroughProperty in new[] { false, true })
            {
                foreach (var entrySetAfterRequest in new[] { false, true })
                {
                    var variant = $"{(expand ? "ExpandGroup" : "CollapseGroup")} with {(keyThroughProperty ? "a Key property" : "a string key")}, entry set {(entrySetAfterRequest ? "after" : "before")} the request";
                    TableView tableView = null;
                    InitialExpansionLayoutHookColumn column = null;
                    ShapedPerson asha = null;
                    ShapedPerson mei = null;
                    var events = new List<string>();
                    var countingKey = keyThroughProperty ? new CountingGroupKey("Architect") : null;
                    object architect = keyThroughProperty ? countingKey : "Architect";
                    var eventsBeforeReveal = 0;

                    RunOnUIThread.Execute(() =>
                    {
                        // Studio > Designer, Platform > Engineer, Research > Architect.
                        var people = MakeShapedPeople();
                        asha = people.First(p => p.Name == "Asha");
                        mei = people.First(p => p.Name == "Mei");
                        var cvs = MakeShapingView(people, "DepartmentName");
                        cvs.GroupDescriptions.Add(new PropertyGroupDescription("Role"));
                        column = new InitialExpansionLayoutHookColumn { Header = "L", Width = new GridLength(80) };
                        tableView = CreateGroupedTable();
                        tableView.Columns.Add(column);
                        // Research starts collapsed, so the Architect header is never shown before the request.
                        tableView.SetInitialGroupExpansionByKey("Research", false);
                        if (!entrySetAfterRequest)
                        {
                            tableView.SetInitialGroupExpansionByKey("Architect", false);
                        }
                        tableView.ItemsSource = cvs.View;
                        tableView.GroupExpanding += (s, e) => events.Add("expanding:" + e.GroupKey);
                        tableView.GroupCollapsed += (s, e) => events.Add("collapsed:" + e.GroupKey);
                        LoadContent(tableView);
                    });

                    SettleLayout(tableView);

                    RunOnUIThread.Execute(() =>
                    {
                        Verify.AreEqual(-1, tableView.IndexOf(mei), variant + ": precondition: Architect is hidden under collapsed Research.");
                        if (entrySetAfterRequest)
                        {
                            // No entry exists when the request is made.
                            tableView.ClearInitialGroupExpansion();
                        }
                        var rows = GetRealizedRows(tableView);
                        Verify.IsGreaterThan(rows.Count, 0, variant + ": precondition: a row is realized.");

                        var ran = false;
                        var posted = false;
                        var keyReads = -1;
                        column.OnNextMeasure = () =>
                        {
                            ran = true;
                            var ashaIndex = tableView.IndexOf(asha);
                            tableView.CollapseGroup("Designer");
                            posted = ashaIndex >= 0 && tableView.IndexOf(asha) == ashaIndex;
                            var readsBefore = countingKey?.Reads ?? 0;
                            if (expand)
                            {
                                tableView.ExpandGroup(architect);
                            }
                            else
                            {
                                tableView.CollapseGroup(architect);
                            }
                            keyReads = (countingKey?.Reads ?? 0) - readsBefore;
                        };
                        ((FrameworkElement)GetCellContent(GetRowCell(rows[0], 2))).InvalidateMeasure();
                        // The row too, so the cell is measured from inside the row's measure: a TableView layout callback.
                        rows[0].InvalidateMeasure();
                        tableView.UpdateLayout();
                        Verify.IsTrue(ran, variant + ": precondition: the requests ran inside a cell's measure.");
                        Verify.IsTrue(posted, variant + ": precondition: the requests were posted (Designer still expanded right after CollapseGroup).");
                        Verify.AreEqual(0, keyReads, variant + ": the key's Key property is not read inside layout.");

                        if (entrySetAfterRequest)
                        {
                            tableView.SetInitialGroupExpansionByKey("Architect", false);
                        }
                        // Before the posted requests run, Research expands and shows the Architect header for the first time.
                        eventsBeforeReveal = events.Count;
                        tableView.ExpandGroup("Research");
                        Verify.AreEqual(expand, tableView.IndexOf(mei) >= 0, variant + (expand
                            ? ": the posted ExpandGroup(Architect) wins over its disagreeing entry on first reveal."
                            : ": the entry, which agrees with the posted CollapseGroup(Architect), applies on first reveal."));
                    });

                    SettleLayout(tableView);

                    RunOnUIThread.Execute(() =>
                    {
                        var architectEvents = events.Skip(eventsBeforeReveal).Where(e => e.EndsWith(":Architect")).ToList();
                        Verify.AreEqual(0, architectEvents.Count,
                            variant + ": the posted request did not change Architect again (" + string.Join(", ", architectEvents) + ").");
                        var labels = GetProjectedLabels(tableView, includeCount: false);
                        Verify.AreEqual(expand, labels.Contains("Mei"), variant + ": Architect keeps its state.");
                        Verify.IsFalse(labels.Contains("Asha"), variant + ": the posted CollapseGroup(Designer) ran.");
                    });
                }
            }
        }

        [TestMethod]
        [TestProperty("Description", "Verifies ExpandGroup made inside a TableView layout callback (posted) with a key named through its Key property names, in each build, the group its Key property names then: when the Key property changes before the posted request runs, the group it names now, first shown meanwhile, does not take its disagreeing initial expansion entry.")]
        public void VerifyDeferredRequestFollowsChangedKeyProperty()
        {
            TableView tableView = null;
            InitialExpansionLayoutHookColumn column = null;
            ShapedPerson asha = null;
            ShapedPerson mei = null;
            var events = new List<string>();
            var key = new CountingGroupKey("Engineer");
            var eventsBeforeReveal = 0;

            RunOnUIThread.Execute(() =>
            {
                // Studio > Designer, Platform > Engineer, Research > Architect.
                var people = MakeShapedPeople();
                asha = people.First(p => p.Name == "Asha");
                mei = people.First(p => p.Name == "Mei");
                var cvs = MakeShapingView(people, "DepartmentName");
                cvs.GroupDescriptions.Add(new PropertyGroupDescription("Role"));
                column = new InitialExpansionLayoutHookColumn { Header = "L", Width = new GridLength(80) };
                tableView = CreateGroupedTable();
                tableView.Columns.Add(column);
                // Research starts collapsed, so the Architect header is never shown before the request.
                tableView.SetInitialGroupExpansionByKey("Research", false);
                tableView.SetInitialGroupExpansionByKey("Architect", false);
                tableView.ItemsSource = cvs.View;
                tableView.GroupExpanding += (s, e) => events.Add("expanding:" + e.GroupKey);
                tableView.GroupCollapsed += (s, e) => events.Add("collapsed:" + e.GroupKey);
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(-1, tableView.IndexOf(mei), "Precondition: Architect is hidden under collapsed Research.");
                var posted = false;
                var ran = RunInsideTableViewLayout(tableView, column, () =>
                {
                    var ashaIndex = tableView.IndexOf(asha);
                    tableView.CollapseGroup("Designer");
                    posted = ashaIndex >= 0 && tableView.IndexOf(asha) == ashaIndex;
                    tableView.ExpandGroup(key);
                });
                Verify.IsTrue(ran, "Precondition: the requests ran inside a cell's measure.");
                Verify.IsTrue(posted, "Precondition: the requests were posted (Designer still expanded right after CollapseGroup).");

                // A build made while the requests are posted reads the key's Key property, which names Engineer then.
                var readsBefore = key.Reads;
                tableView.CollapseGroup("Platform");
                Verify.IsGreaterThan(key.Reads, readsBefore, "Precondition: a build read the key's Key property while the request was posted.");

                // The Key property names Architect now. Before the posted requests run, Research expands and shows the
                // Architect header for the first time.
                key.Key = "Architect";
                eventsBeforeReveal = events.Count;
                tableView.ExpandGroup("Research");
                Verify.IsTrue(tableView.IndexOf(mei) >= 0,
                    "The posted ExpandGroup(key), whose Key property names Architect now, wins over Architect's disagreeing entry on first reveal.");
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                var architectEvents = events.Skip(eventsBeforeReveal).Where(e => e.EndsWith(":Architect")).ToList();
                Verify.AreEqual(0, architectEvents.Count, "The posted request did not change Architect again (" + string.Join(", ", architectEvents) + ").");
                Verify.IsTrue(tableView.IndexOf(mei) >= 0, "Architect stays expanded.");
                Verify.AreEqual(-1, tableView.IndexOf(asha), "The posted CollapseGroup(Designer) ran.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies ExpandGroup made inside a TableView layout callback (posted) and superseded by CollapseAllGroups before it runs does nothing, also after ItemsSource is replaced meanwhile: a hidden subgroup of the new rows takes its initial expansion entry when its header is first shown, before or after the posted request runs.")]
        public void VerifyDeferredRequestSupersededByBulkRequestHoldsBackNoEntry()
        {
            foreach (var revealBeforeDispatch in new[] { false, true })
            {
                var variant = revealBeforeDispatch ? "Revealed before the posted request runs" : "Revealed after the posted request runs";
                TableView tableView = null;
                InitialExpansionLayoutHookColumn column = null;
                ShapedPerson asha = null;
                ShapedPerson newAsha = null;
                ShapedPerson newMei = null;
                var events = new List<string>();
                var eventsBeforeReveal = 0;

                RunOnUIThread.Execute(() =>
                {
                    // Studio > Designer, Platform > Engineer, Research > Architect; Research starts collapsed, so the
                    // Architect header is never shown before the request.
                    var people = MakeShapedPeople();
                    asha = people.First(p => p.Name == "Asha");
                    var cvs = MakeShapingView(people, "DepartmentName");
                    cvs.GroupDescriptions.Add(new PropertyGroupDescription("Role"));
                    column = new InitialExpansionLayoutHookColumn { Header = "L", Width = new GridLength(80) };
                    tableView = CreateGroupedTable();
                    tableView.Columns.Add(column);
                    tableView.SetInitialGroupExpansionByKey("Research", false);
                    tableView.SetInitialGroupExpansionByKey("Architect", false);
                    tableView.ItemsSource = cvs.View;
                    tableView.GroupExpanding += (s, e) => events.Add("expanding:" + e.GroupKey);
                    LoadContent(tableView);
                });

                SettleLayout(tableView);

                RunOnUIThread.Execute(() =>
                {
                    var posted = false;
                    var ran = RunInsideTableViewLayout(tableView, column, () =>
                    {
                        var ashaIndex = tableView.IndexOf(asha);
                        tableView.CollapseGroup("Designer");
                        posted = ashaIndex >= 0 && tableView.IndexOf(asha) == ashaIndex;
                        tableView.ExpandGroup("Architect");
                    });
                    Verify.IsTrue(ran, variant + ": precondition: the requests ran inside a cell's measure.");
                    Verify.IsTrue(posted, variant + ": precondition: the requests were posted (Designer still expanded right after CollapseGroup).");

                    // Supersedes both posted requests. Then another ItemsSource, whose Research and Architect take their entries.
                    tableView.CollapseAllGroups();
                    var newPeople = MakeShapedPeople();
                    newAsha = newPeople.First(p => p.Name == "Asha");
                    newMei = newPeople.First(p => p.Name == "Mei");
                    var newCvs = MakeShapingView(newPeople, "DepartmentName");
                    newCvs.GroupDescriptions.Add(new PropertyGroupDescription("Role"));
                    tableView.ItemsSource = newCvs.View;
                    Verify.AreEqual(-1, tableView.IndexOf(newMei), variant + ": precondition: Architect is hidden under collapsed Research in the new rows.");

                    if (revealBeforeDispatch)
                    {
                        eventsBeforeReveal = events.Count;
                        tableView.ExpandGroup("Research");
                        Verify.AreEqual(-1, tableView.IndexOf(newMei),
                            variant + ": Architect takes its entry on first reveal: the superseded ExpandGroup(Architect) does not hold it back.");
                    }
                });

                SettleLayout(tableView);

                RunOnUIThread.Execute(() =>
                {
                    if (!revealBeforeDispatch)
                    {
                        eventsBeforeReveal = events.Count;
                        tableView.ExpandGroup("Research");
                    }
                    Verify.AreEqual(-1, tableView.IndexOf(newMei),
                        variant + ": Architect takes its entry on first reveal: the superseded ExpandGroup(Architect) did not mark it as requested.");
                    Verify.IsTrue(tableView.IndexOf(newAsha) >= 0, variant + ": the superseded CollapseGroup(Designer) did nothing in the new rows.");
                    Verify.IsFalse(events.Skip(eventsBeforeReveal).Contains("expanding:Architect"), variant + ": nothing expanded Architect.");
                });
            }
        }

        [TestMethod]
        [TestProperty("Description", "Verifies ExpandGroup made inside a TableView layout callback (posted) holds back a disagreeing initial expansion entry in the first projection of an ItemsSource set before it runs, which it then runs against, whether it names the group by key or by a TableViewGroupInfo of the previous rows: the group is not shown collapsed and then expanded.")]
        public void VerifyDeferredRequestHoldsBackEntryInNewItemsSource()
        {
            foreach (var byGroupInfo in new[] { false, true })
            {
                var variant = byGroupInfo ? "By TableViewGroupInfo" : "By key";
                TableView tableView = null;
                InitialExpansionLayoutHookColumn column = null;
                ShapedPerson asha = null;
                ShapedPerson newAsha = null;
                ShapedPerson newDiego = null;
                var events = new List<string>();
                var eventsBeforeSwap = 0;

                RunOnUIThread.Execute(() =>
                {
                    // Designer, Engineer, Architect.
                    var people = MakeShapedPeople();
                    asha = people.First(p => p.Name == "Asha");
                    column = new InitialExpansionLayoutHookColumn { Header = "L", Width = new GridLength(80) };
                    tableView = CreateGroupedTable(MakeShapingView(people, "Role").View);
                    tableView.Columns.Add(column);
                    tableView.GroupExpanding += (s, e) => events.Add("expanding:" + e.GroupKey);
                    tableView.GroupCollapsed += (s, e) => events.Add("collapsed:" + e.GroupKey);
                    LoadContent(tableView);
                });

                SettleLayout(tableView);

                RunOnUIThread.Execute(() =>
                {
                    object engineer = byGroupInfo ? GetGroupInfoByKey(tableView, "Engineer") : "Engineer";
                    Verify.IsNotNull(engineer, variant + ": precondition: the Engineer header is realized.");
                    var posted = false;
                    var ran = RunInsideTableViewLayout(tableView, column, () =>
                    {
                        var ashaIndex = tableView.IndexOf(asha);
                        tableView.CollapseGroup("Designer");
                        posted = ashaIndex >= 0 && tableView.IndexOf(asha) == ashaIndex;
                        tableView.ExpandGroup(engineer);
                    });
                    Verify.IsTrue(ran, variant + ": precondition: the requests ran inside a cell's measure.");
                    Verify.IsTrue(posted, variant + ": precondition: the requests were posted (Designer still expanded right after CollapseGroup).");

                    // Before the posted requests run: an entry for Engineer, then another ItemsSource.
                    tableView.SetInitialGroupExpansionByKey("Engineer", false);
                    var newPeople = MakeShapedPeople();
                    newAsha = newPeople.First(p => p.Name == "Asha");
                    newDiego = newPeople.First(p => p.Name == "Diego");
                    eventsBeforeSwap = events.Count;
                    tableView.ItemsSource = MakeShapingView(newPeople, "Role").View;
                    Verify.IsTrue(tableView.IndexOf(newDiego) >= 0,
                        variant + ": the posted ExpandGroup, which runs against the new rows, wins over Engineer's disagreeing entry in their first projection.");
                });

                SettleLayout(tableView);

                RunOnUIThread.Execute(() =>
                {
                    Verify.IsFalse(events.Skip(eventsBeforeSwap).Contains("expanding:Engineer"), variant + ": the posted ExpandGroup did not change Engineer again.");
                    Verify.IsTrue(tableView.IndexOf(newDiego) >= 0, variant + ": Engineer stays expanded.");
                    Verify.AreEqual(-1, tableView.IndexOf(newAsha), variant + ": the posted CollapseGroup(Designer) ran against the new rows.");
                });
            }
        }

        [TestMethod]
        [TestProperty("Description", "Verifies ExpandAllGroups or CollapseAllGroups made inside a TableView layout callback (posted), and still posted when ItemsSource is replaced, holds back only the initial expansion entries that disagree with it in the first projection of the new rows, which it runs against: an agreeing entry applies, and no group is shown in an entry's state and then changed by the request.")]
        public void VerifyPostedBulkRequestHoldsBackOnlyDisagreeingEntriesInNewItemsSource()
        {
            foreach (var expand in new[] { true, false })
            {
                var variant = expand ? "ExpandAllGroups, disagreeing entry" : "CollapseAllGroups, agreeing entry";
                TableView tableView = null;
                InitialExpansionLayoutHookColumn column = null;
                ShapedPerson asha = null;
                ShapedPerson newAsha = null;
                ShapedPerson newDiego = null;
                var events = new List<string>();
                var eventsBeforeSwap = 0;

                RunOnUIThread.Execute(() =>
                {
                    // Designer, Engineer, Architect.
                    var people = MakeShapedPeople();
                    asha = people.First(p => p.Name == "Asha");
                    column = new InitialExpansionLayoutHookColumn { Header = "L", Width = new GridLength(80) };
                    tableView = CreateGroupedTable(MakeShapingView(people, "Role").View);
                    tableView.Columns.Add(column);
                    tableView.GroupExpanding += (s, e) => events.Add("expanding:" + e.GroupKey);
                    tableView.GroupCollapsed += (s, e) => events.Add("collapsed:" + e.GroupKey);
                    LoadContent(tableView);
                });

                SettleLayout(tableView);

                if (expand)
                {
                    // So ExpandAllGroups has a group to change: it is posted if Designer is still collapsed right after it.
                    RunOnUIThread.Execute(() => tableView.CollapseGroup("Designer"));
                    SettleLayout(tableView);
                }

                RunOnUIThread.Execute(() =>
                {
                    Verify.AreEqual(expand, tableView.IndexOf(asha) < 0, variant + ": precondition: Designer is " + (expand ? "collapsed." : "expanded."));
                    var posted = false;
                    var ran = RunInsideTableViewLayout(tableView, column, () =>
                    {
                        if (expand)
                        {
                            tableView.ExpandAllGroups();
                        }
                        else
                        {
                            tableView.CollapseAllGroups();
                        }
                        posted = expand ? tableView.IndexOf(asha) < 0 : tableView.IndexOf(asha) >= 0;
                    });
                    Verify.IsTrue(ran, variant + ": precondition: the request ran inside a cell's measure.");
                    Verify.IsTrue(posted, variant + ": precondition: the request was posted (Designer unchanged right after it).");

                    // Before the posted request runs: an entry for Engineer, then another ItemsSource.
                    tableView.SetInitialGroupExpansionByKey("Engineer", false);
                    var newPeople = MakeShapedPeople();
                    newAsha = newPeople.First(p => p.Name == "Asha");
                    newDiego = newPeople.First(p => p.Name == "Diego");
                    eventsBeforeSwap = events.Count;
                    tableView.ItemsSource = MakeShapingView(newPeople, "Role").View;
                    if (expand)
                    {
                        Verify.IsTrue(tableView.IndexOf(newDiego) >= 0,
                            variant + ": the posted ExpandAllGroups, which runs against the new rows, wins over Engineer's disagreeing entry in their first projection.");
                    }
                    else
                    {
                        Verify.AreEqual(-1, tableView.IndexOf(newDiego),
                            variant + ": Engineer's entry, which agrees with the posted CollapseAllGroups, applies to the first projection of the new rows.");
                    }
                });

                SettleLayout(tableView);

                RunOnUIThread.Execute(() =>
                {
                    var engineerEvents = events.Skip(eventsBeforeSwap).Where(e => e.EndsWith(":Engineer")).ToList();
                    Verify.AreEqual(0, engineerEvents.Count, variant + ": the posted request did not change Engineer (" + string.Join(", ", engineerEvents) + ").");
                    Verify.AreEqual(expand, tableView.IndexOf(newDiego) >= 0, variant + ": Engineer keeps its first state.");
                    if (!expand)
                    {
                        Verify.AreEqual(-1, tableView.IndexOf(newAsha), variant + ": the posted CollapseAllGroups ran against the new rows.");
                    }
                });
            }
        }

        [TestMethod]
        [TestProperty("Description", "Verifies that when several requests made inside a TableView layout callback (posted) name one group (ExpandAllGroups then CollapseGroup, or ExpandGroup then CollapseGroup), its initial expansion entry in the first projection of an ItemsSource set before they run must agree with the one that runs first: an entry that agrees only with the later one is held back, so the requests change the group once.")]
        public void VerifyFirstOfSeveralPostedRequestsDecidesWhetherEntryApplies()
        {
            foreach (var bulkFirst in new[] { true, false })
            {
                var variant = bulkFirst ? "ExpandAllGroups, then CollapseGroup(Engineer)" : "ExpandGroup(Engineer), then CollapseGroup(Engineer)";
                TableView tableView = null;
                InitialExpansionLayoutHookColumn column = null;
                ShapedPerson asha = null;
                ShapedPerson diego = null;
                ShapedPerson newDiego = null;
                var events = new List<string>();
                var eventsBeforeSwap = 0;

                RunOnUIThread.Execute(() =>
                {
                    // Designer, Engineer, Architect.
                    var people = MakeShapedPeople();
                    asha = people.First(p => p.Name == "Asha");
                    diego = people.First(p => p.Name == "Diego");
                    column = new InitialExpansionLayoutHookColumn { Header = "L", Width = new GridLength(80) };
                    tableView = CreateGroupedTable(MakeShapingView(people, "Role").View);
                    tableView.Columns.Add(column);
                    tableView.GroupExpanding += (s, e) => events.Add("expanding:" + e.GroupKey);
                    tableView.GroupCollapsed += (s, e) => events.Add("collapsed:" + e.GroupKey);
                    LoadContent(tableView);
                });

                SettleLayout(tableView);

                // So ExpandAllGroups has a group to change: it is posted if Designer is still collapsed right after it.
                RunOnUIThread.Execute(() => tableView.CollapseGroup("Designer"));
                SettleLayout(tableView);

                RunOnUIThread.Execute(() =>
                {
                    var posted = false;
                    var ran = RunInsideTableViewLayout(tableView, column, () =>
                    {
                        if (bulkFirst)
                        {
                            tableView.ExpandAllGroups();
                        }
                        else
                        {
                            tableView.ExpandGroup("Engineer");
                        }
                        tableView.CollapseGroup("Engineer");
                        posted = tableView.IndexOf(asha) < 0 && tableView.IndexOf(diego) >= 0;
                    });
                    Verify.IsTrue(ran, variant + ": precondition: the requests ran inside a cell's measure.");
                    Verify.IsTrue(posted, variant + ": precondition: the requests were posted (no group changed right after them).");

                    // Before the posted requests run: an entry for Engineer that agrees only with the later request, then
                    // another ItemsSource.
                    tableView.SetInitialGroupExpansionByKey("Engineer", false);
                    var newPeople = MakeShapedPeople();
                    newDiego = newPeople.First(p => p.Name == "Diego");
                    eventsBeforeSwap = events.Count;
                    tableView.ItemsSource = MakeShapingView(newPeople, "Role").View;
                    Verify.IsTrue(tableView.IndexOf(newDiego) >= 0,
                        variant + ": Engineer's entry, which disagrees with the request that runs first, is held back in the new rows' first projection.");
                });

                SettleLayout(tableView);

                RunOnUIThread.Execute(() =>
                {
                    VerifySequence(new[] { "collapsed:Engineer" }, events.Skip(eventsBeforeSwap).Where(e => e.EndsWith(":Engineer")).ToList(),
                        variant + ": the requests changed Engineer once");
                    Verify.AreEqual(-1, tableView.IndexOf(newDiego), variant + ": the posted CollapseGroup(Engineer) ran last.");
                });
            }
        }

        [TestMethod]
        [TestProperty("Description", "Verifies ExpandGroup made inside a TableView layout callback (posted) with a group object of the rows that is not an ICollectionViewGroup (a vector with a Key property) names, in the rows of an ItemsSource set before it runs, the group its Key property names, as the request does when it runs there: it holds back that group's disagreeing initial expansion entry in their first projection.")]
        public void VerifyDeferredRequestWithKeyedGroupObjectFollowsItsKeyInNewItemsSource()
        {
            TableView tableView = null;
            InitialExpansionLayoutHookColumn column = null;
            ShapedPerson asha = null;
            ShapedPerson newAsha = null;
            ShapedPerson newDiego = null;
            KeyedVectorGroup engineer = null;
            var events = new List<string>();
            var eventsBeforeSwap = 0;

            RunOnUIThread.Execute(() =>
            {
                // Designer, Engineer, Architect: each group a vector of its people with a Key property.
                var people = MakeShapedPeople();
                asha = people.First(p => p.Name == "Asha");
                var groups = KeyedVectorGroup.ByRole(people);
                engineer = groups.Cast<KeyedVectorGroup>().First(g => g.Key == "Engineer");
                column = new InitialExpansionLayoutHookColumn { Header = "L", Width = new GridLength(80) };
                tableView = CreateGroupedTable(new AppCollectionView(people, groups));
                tableView.Columns.Add(column);
                tableView.GroupExpanding += (s, e) => events.Add("expanding:" + e.GroupKey);
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                var posted = false;
                var ran = RunInsideTableViewLayout(tableView, column, () =>
                {
                    var ashaIndex = tableView.IndexOf(asha);
                    tableView.CollapseGroup("Designer");
                    posted = ashaIndex >= 0 && tableView.IndexOf(asha) == ashaIndex;
                    tableView.ExpandGroup(engineer);
                });
                Verify.IsTrue(ran, "Precondition: the requests ran inside a cell's measure.");
                Verify.IsTrue(posted, "Precondition: the requests were posted (Designer still expanded right after CollapseGroup).");

                // Before the posted requests run: an entry for Engineer, then another ItemsSource with new group objects.
                tableView.SetInitialGroupExpansionByKey("Engineer", false);
                var newPeople = MakeShapedPeople();
                newAsha = newPeople.First(p => p.Name == "Asha");
                newDiego = newPeople.First(p => p.Name == "Diego");
                eventsBeforeSwap = events.Count;
                tableView.ItemsSource = new AppCollectionView(newPeople, KeyedVectorGroup.ByRole(newPeople));
                Verify.IsTrue(tableView.IndexOf(newDiego) >= 0,
                    "The posted ExpandGroup with the previous rows' Engineer group, which names the new Engineer group by its Key when it runs, wins over Engineer's disagreeing entry in their first projection.");
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsFalse(events.Skip(eventsBeforeSwap).Contains("expanding:Engineer"), "The posted ExpandGroup did not change Engineer again.");
                Verify.IsTrue(tableView.IndexOf(newDiego) >= 0, "Engineer stays expanded.");
                Verify.AreEqual(-1, tableView.IndexOf(newAsha), "The posted CollapseGroup(Designer) ran against the new rows.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies ExpandGroup posted by app code that an ItemsSource adoption runs after the new rows were built (the previous source's SortDescriptions remove accessor, while a superseded bulk request made inside a TableView layout callback is still posted) holds back the group's disagreeing initial expansion entry in the rows the adoption shows, which it runs against.")]
        public void VerifyRequestPostedAfterAdoptedRowsWereBuiltHoldsBackEntry()
        {
            TableView tableView = null;
            InitialExpansionLayoutHookColumn column = null;
            AppShapingView previous = null;
            ShapedPerson asha = null;
            ShapedPerson newDiego = null;
            var events = new List<string>();
            var eventsBeforeSwap = 0;

            RunOnUIThread.Execute(() =>
            {
                // A previous source the table follows through its SortDescriptions, grouped by the app (Designer, Engineer,
                // Architect): adopting the next source revokes that handler, which runs the app's remove accessor after the
                // next source's rows were built.
                var people = MakeShapedPeople();
                asha = people.First(p => p.Name == "Asha");
                var roles = new AppObservableVector<object>();
                foreach (var role in people.GroupBy(person => person.Role))
                {
                    roles.Add(AppViewGroup.WithItems(role.Key, role));
                }
                previous = new AppShapingView(people.Cast<object>()) { Groups = roles };
                column = new InitialExpansionLayoutHookColumn { Header = "L", Width = new GridLength(80) };
                tableView = CreateGroupedTable(previous);
                tableView.Columns.Add(column);
                tableView.GroupExpanding += (s, e) => events.Add("expanding:" + e.GroupKey);
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                // A bulk request posted from layout and superseded at once: no request is pending, but a per-group request
                // made before it runs is posted behind it.
                var posted = false;
                var ran = RunInsideTableViewLayout(tableView, column, () =>
                {
                    tableView.CollapseAllGroups();
                    posted = tableView.IndexOf(asha) >= 0;
                });
                Verify.IsTrue(ran, "Precondition: CollapseAllGroups ran inside a cell's measure.");
                Verify.IsTrue(posted, "Precondition: CollapseAllGroups was posted (Designer still expanded right after it).");
                tableView.ExpandAllGroups();

                var removes = 0;
                ((AppObservableVector<SortDescription>)previous.SortDescriptions).VectorChangedRemoved = () =>
                {
                    if (removes++ == 0)
                    {
                        tableView.ExpandGroup("Engineer");
                    }
                };
                tableView.SetInitialGroupExpansionByKey("Engineer", false);
                var newPeople = MakeShapedPeople();
                newDiego = newPeople.First(p => p.Name == "Diego");
                eventsBeforeSwap = events.Count;
                tableView.ItemsSource = MakeShapingView(newPeople, "Role").View;
                Verify.IsTrue(removes > 0, "Precondition: the previous source's remove accessor ran while the ItemsSource was adopted.");
                Verify.IsTrue(tableView.IndexOf(newDiego) >= 0,
                    "ExpandGroup(Engineer), posted after the new rows were built and run against them, wins over Engineer's disagreeing entry in the rows the adoption shows.");
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsFalse(events.Skip(eventsBeforeSwap).Contains("expanding:Engineer"), "The posted ExpandGroup(Engineer) did not change Engineer again.");
                Verify.IsTrue(tableView.IndexOf(newDiego) >= 0, "Engineer stays expanded.");
            });
        }

        // Runs action inside a TableView layout callback: the measure of the first realized row's hook cell (the third
        // column), measured from inside its row's measure. False when no row is realized or the cell was not measured.
        private static bool RunInsideTableViewLayout(TableView tableView, InitialExpansionLayoutHookColumn column, Action action)
        {
            var rows = GetRealizedRows(tableView);
            if (rows.Count == 0)
            {
                return false;
            }

            var ran = false;
            column.OnNextMeasure = () =>
            {
                ran = true;
                action();
            };
            ((FrameworkElement)GetCellContent(GetRowCell(rows[0], 2))).InvalidateMeasure();
            // The row too, so the cell is measured from inside the row's measure: a TableView layout callback.
            rows[0].InvalidateMeasure();
            tableView.UpdateLayout();
            return ran;
        }

        [TestMethod]
        [TestProperty("Description", "Verifies initial expansion entries changed by app code that an ItemsSource adoption runs after its rows were built (the previous source's SortDescriptions remove accessor) apply to the rows the adoption shows.")]
        public void VerifyInitialGroupExpansionChangedAfterAdoptedRowsWereBuiltApplies()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                // A previous source the table follows through its SortDescriptions: adopting the next source revokes that
                // handler, which runs the app's remove accessor after the next source's rows were built.
                var previous = new AppShapingView(MakeShapedPeople().Cast<object>());
                tableView = CreateGroupedTable(previous);
                var removes = 0;
                ((AppObservableVector<SortDescription>)previous.SortDescriptions).VectorChangedRemoved = () =>
                {
                    if (removes++ == 0)
                    {
                        tableView.ClearInitialGroupExpansion();
                        tableView.SetInitialGroupExpansionByKey("Architect", false);
                    }
                };
                tableView.SetInitialGroupExpansionByKey("Engineer", false);

                var people = MakeShapedPeople();
                tableView.ItemsSource = MakeShapingView(people, "Role").View;

                Verify.IsTrue(removes > 0, "Precondition: the previous source's remove accessor ran while the ItemsSource was adopted.");
                Verify.IsTrue(tableView.IndexOf(people.First(p => p.Name == "Diego")) >= 0,
                    "The entry cleared during the adoption must not collapse Engineer.");
                Verify.AreEqual(-1, tableView.IndexOf(people.First(p => p.Name == "Mei")),
                    "The entry set during the adoption must collapse Architect.");
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                VerifySequence(new[] { "#Designer", "Asha", "Ines", "#Engineer", "Diego", "Rafa", "Owen", "#Architect" },
                    GetProjectedLabels(tableView, includeCount: false), "the entries current when the adoption ends apply");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies CollapseAllGroups made by app code in the view's CollectionGroups getter during the first ItemsSource adoption, before the table knows the rows are grouped, collapses every group of the first rows and wins over an initial expansion entry.")]
        public void VerifyBulkRequestFromCollectionGroupsGetterAppliesToFirstRows()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                var people = MakeShapedPeople().Cast<object>().ToList();
                var roles = new AppObservableVector<object>();
                foreach (var role in people.GroupBy(person => ((ShapedPerson)person).Role))
                {
                    roles.Add(AppViewGroup.WithItems(role.Key, role));
                }
                var view = new AppCollectionView(people, roles);
                var reads = 0;
                view.OnCollectionGroupsRead = () =>
                {
                    view.OnCollectionGroupsRead = null;
                    reads++;
                    tableView.CollapseAllGroups();
                    return roles;
                };

                tableView = CreateGroupedTable(null);
                tableView.SetInitialGroupExpansionByKey("Engineer", true);
                tableView.ItemsSource = view;

                Verify.AreEqual(1, reads, "Precondition: CollapseAllGroups ran in the CollectionGroups getter while the ItemsSource was adopted.");
                Verify.AreEqual(-1, tableView.IndexOf(people.First(p => ((ShapedPerson)p).Name == "Asha")),
                    "The first rows take the bulk state requested before they were grouped.");
                Verify.AreEqual(-1, tableView.IndexOf(people.First(p => ((ShapedPerson)p).Name == "Diego")),
                    "The bulk request wins over Engineer's entry.");
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
                VerifySequence(new[] { "#Designer", "#Engineer", "#Architect" }, GetProjectedLabels(tableView, includeCount: false),
                    "every group of the first rows starts collapsed"));
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a bulk request made by app code while the first ItemsSource is adopted (a group getter) stops initial expansion entries for that ItemsSource's first rows.")]
        public void VerifyBulkRequestDuringFirstAdoptionSuppressesInitialGroupExpansion()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                var people = MakeShapedPeople().Cast<object>().ToList();
                var roles = new AppObservableVector<object>();
                var reads = 0;
                foreach (var role in people.GroupBy(person => ((ShapedPerson)person).Role))
                {
                    var group = new HookedAppViewGroup(role.Key, role);
                    if (role.Key == "Designer")
                    {
                        group.OnGroupItemsRead = () =>
                        {
                            if (reads++ == 0)
                            {
                                tableView.ExpandAllGroups();
                            }
                        };
                    }
                    roles.Add(group);
                }

                tableView = CreateGroupedTable(null);
                tableView.SetInitialGroupExpansionByKey("Engineer", false);
                tableView.ItemsSource = new AppCollectionView(people, roles);

                Verify.IsTrue(reads > 0, "Precondition: the group getter ran while the ItemsSource was adopted.");
                Verify.IsTrue(tableView.IndexOf(people.First(p => ((ShapedPerson)p).Name == "Diego")) >= 0,
                    "After the bulk request, Engineer takes the default state, not its entry.");
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
                Verify.IsTrue(GetProjectedLabels(tableView, includeCount: false).Contains("Diego"), "Engineer stays expanded."));
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a group that takes a duplicate-key slot another (shown) group left does not take that group's history: when it becomes the only subgroup with the key and is first shown, its initial expansion entry applies.")]
        public void VerifyInitialGroupExpansionIgnoresHistoryOfReusedDuplicateSlot()
        {
            TableView tableView = null;
            AppViewGroup platform = null;
            AppViewGroup firstSenior = null;
            AppViewGroup secondSenior = null;
            object owen = null;

            RunOnUIThread.Execute(() =>
            {
                var people = MakeShapedPeople(); // Asha, Diego, Mei, Rafa, Ines, Owen
                owen = people[5];
                platform = new AppViewGroup { Group = "Platform" };
                firstSenior = AppViewGroup.WithItems("Senior", new object[] { people[1] });
                secondSenior = AppViewGroup.WithItems("Senior", new object[] { people[3] });
                platform.GroupItems.Add(firstSenior);
                platform.GroupItems.Add(secondSenior);
                var groups = new AppObservableVector<object>();
                groups.Add(platform);
                tableView = CreateGroupedTable();
                tableView.SetInitialGroupExpansionByKey("Senior", false);
                tableView.ItemsSource = new AppCollectionView(people.Cast<object>(), groups);
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(2, GetProjectedLabels(tableView, includeCount: false).Count(label => label == "#Senior"),
                    "Precondition: both Senior subgroups are shown (the key is ambiguous, so the entry does not apply).");
                tableView.CollapseGroup("Platform");
            });

            SettleLayout(tableView);

            // The second (shown) Senior leaves its slot; a new Senior takes it while hidden; then the first leaves.
            RunOnUIThread.Execute(() => platform.GroupItems.Remove(secondSenior));
            SettleLayout(tableView);
            RunOnUIThread.Execute(() => platform.GroupItems.Add(AppViewGroup.WithItems("Senior", new object[] { owen })));
            SettleLayout(tableView);
            RunOnUIThread.Execute(() => platform.GroupItems.Remove(firstSenior));
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                VerifySequence(new[] { "#Platform" }, GetProjectedLabels(tableView, includeCount: false), "precondition: Platform is collapsed");
                tableView.ExpandGroup("Platform");
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                var labels = GetProjectedLabels(tableView, includeCount: false);
                Verify.AreEqual(1, labels.Count(label => label == "#Senior"), "Expanding Platform shows the remaining Senior subgroup.");
                Verify.IsFalse(GetGroupInfoByKey(tableView, "Senior").IsExpanded,
                    "The Senior subgroup, never shown, takes its initial state, not the history of the group that left its slot.");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a group that replaces one of several (shown) subgroups sharing a key in place (ItemChanged) does not take its history: when it becomes the only subgroup with the key and is first shown, its initial expansion entry applies.")]
        public void VerifyInitialGroupExpansionIgnoresHistoryOfDuplicateReplacedInPlace()
        {
            TableView tableView = null;
            AppViewGroup platform = null;
            AppViewGroup firstSenior = null;
            object owen = null;

            RunOnUIThread.Execute(() =>
            {
                var people = MakeShapedPeople(); // Asha, Diego, Mei, Rafa, Ines, Owen
                owen = people[5];
                platform = new AppViewGroup { Group = "Platform" };
                firstSenior = AppViewGroup.WithItems("Senior", new object[] { people[1] });
                platform.GroupItems.Add(firstSenior);
                platform.GroupItems.Add(AppViewGroup.WithItems("Senior", new object[] { people[3] }));
                var groups = new AppObservableVector<object>();
                groups.Add(platform);
                tableView = CreateGroupedTable();
                tableView.SetInitialGroupExpansionByKey("Senior", false);
                tableView.ItemsSource = new AppCollectionView(people.Cast<object>(), groups);
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(2, GetProjectedLabels(tableView, includeCount: false).Count(label => label == "#Senior"),
                    "Precondition: both Senior subgroups are shown (the key is ambiguous, so the entry does not apply).");
                tableView.CollapseGroup("Platform");
            });

            SettleLayout(tableView);

            // While hidden, the second (shown) Senior is replaced in place by a new one; then the first leaves.
            RunOnUIThread.Execute(() => platform.GroupItems[1] = AppViewGroup.WithItems("Senior", new object[] { owen }));
            SettleLayout(tableView);
            RunOnUIThread.Execute(() => platform.GroupItems.Remove(firstSenior));
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                VerifySequence(new[] { "#Platform" }, GetProjectedLabels(tableView, includeCount: false), "precondition: Platform is collapsed");
                tableView.ExpandGroup("Platform");
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                VerifySequence(new[] { "#Platform", "#Senior" }, GetProjectedLabels(tableView, includeCount: false),
                    "the replacement, never shown, takes its initial state, not the history of the group it replaced");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a group that replaces the first of several (shown) subgroups sharing a key in place does not take its history, and neither does a group that takes that key's slot after all of them left at once.")]
        public void VerifyInitialGroupExpansionIgnoresHistoryOfFirstDuplicate()
        {
            TableView tableView = null;
            AppViewGroup platform = null;
            object[] people = null;

            RunOnUIThread.Execute(() =>
            {
                people = MakeShapedPeople().Cast<object>().ToArray(); // Asha, Diego, Mei, Rafa, Ines, Owen
                platform = new AppViewGroup { Group = "Platform" };
                platform.GroupItems.Add(AppViewGroup.WithItems("Senior", new[] { people[1] }));
                platform.GroupItems.Add(AppViewGroup.WithItems("Senior", new[] { people[3] }));
                var groups = new AppObservableVector<object>();
                groups.Add(platform);
                tableView = CreateGroupedTable();
                tableView.SetInitialGroupExpansionByKey("Senior", false);
                tableView.ItemsSource = new AppCollectionView(people, groups);
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(2, GetProjectedLabels(tableView, includeCount: false).Count(label => label == "#Senior"),
                    "Precondition: both Senior subgroups are shown (the key is ambiguous, so the entry does not apply).");
                tableView.CollapseGroup("Platform");
            });

            SettleLayout(tableView);

            // While hidden, the first (shown) Senior is replaced in place by a new one; then the second leaves.
            RunOnUIThread.Execute(() => platform.GroupItems[0] = AppViewGroup.WithItems("Senior", new[] { people[5] }));
            SettleLayout(tableView);
            RunOnUIThread.Execute(() => platform.GroupItems.RemoveAt(1));
            SettleLayout(tableView);
            RunOnUIThread.Execute(() => tableView.ExpandGroup("Platform"));
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                VerifySequence(new[] { "#Platform", "#Senior" }, GetProjectedLabels(tableView, includeCount: false),
                    "the replacement of the first Senior, never shown, takes its initial state");

                // Two shown Seniors again, which leave at once while hidden; then a new one takes the first slot.
                tableView.ExpandGroup("Senior");
                platform.GroupItems.Add(AppViewGroup.WithItems("Senior", new[] { people[3] }));
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(2, GetProjectedLabels(tableView, includeCount: false).Count(label => label == "#Senior"),
                    "Precondition: both Senior subgroups are shown.");
                tableView.CollapseGroup("Platform");
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() => platform.GroupItems.Clear());
            SettleLayout(tableView);
            RunOnUIThread.Execute(() => platform.GroupItems.Add(AppViewGroup.WithItems("Senior", new[] { people[1] })));
            SettleLayout(tableView);
            RunOnUIThread.Execute(() => tableView.ExpandGroup("Platform"));
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                VerifySequence(new[] { "#Platform", "#Senior" }, GetProjectedLabels(tableView, includeCount: false),
                    "a new Senior in the slot that shared groups left takes its initial state");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a subgroup inserted between two (shown) subgroups sharing a key, which takes the slot the second one moves from, does not take that group's history: when it becomes the only subgroup with the key and is first shown, its initial expansion entry applies.")]
        public void VerifyInitialGroupExpansionIgnoresHistoryOfSlotADuplicateMovedFrom()
        {
            TableView tableView = null;
            AppViewGroup platform = null;
            AppViewGroup firstSenior = null;
            AppViewGroup secondSenior = null;
            object owen = null;

            RunOnUIThread.Execute(() =>
            {
                var people = MakeShapedPeople(); // Asha, Diego, Mei, Rafa, Ines, Owen
                owen = people[5];
                platform = new AppViewGroup { Group = "Platform" };
                firstSenior = AppViewGroup.WithItems("Senior", new object[] { people[1] });
                secondSenior = AppViewGroup.WithItems("Senior", new object[] { people[3] });
                platform.GroupItems.Add(firstSenior);
                platform.GroupItems.Add(secondSenior);
                var groups = new AppObservableVector<object>();
                groups.Add(platform);
                tableView = CreateGroupedTable();
                tableView.SetInitialGroupExpansionByKey("Senior", false);
                tableView.ItemsSource = new AppCollectionView(people.Cast<object>(), groups);
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(2, GetProjectedLabels(tableView, includeCount: false).Count(label => label == "#Senior"),
                    "Precondition: both Senior subgroups are shown (the key is ambiguous, so the entry does not apply).");
                tableView.CollapseGroup("Platform");
            });

            SettleLayout(tableView);

            // While hidden, a new Senior is inserted between the two (the second moves to the next slot); then both leave.
            RunOnUIThread.Execute(() => platform.GroupItems.Insert(1, AppViewGroup.WithItems("Senior", new object[] { owen })));
            SettleLayout(tableView);
            RunOnUIThread.Execute(() =>
            {
                platform.GroupItems.Remove(firstSenior);
                platform.GroupItems.Remove(secondSenior);
            });
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                VerifySequence(new[] { "#Platform" }, GetProjectedLabels(tableView, includeCount: false), "precondition: Platform is collapsed");
                tableView.ExpandGroup("Platform");
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                VerifySequence(new[] { "#Platform", "#Senior" }, GetProjectedLabels(tableView, includeCount: false),
                    "the inserted Senior, never shown, takes its initial state, not the history of the group that moved from its slot");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies the subgroups below a duplicate-key slot keep no history once it is left: a new subtree that takes the slot while hidden, then moves to the first slot, shows its leaf with the leaf's initial expansion entry.")]
        public void VerifyInitialGroupExpansionIgnoresHistoryBelowReusedDuplicateSlot()
        {
            TableView tableView = null;
            AppViewGroup platform = null;
            AppViewGroup firstBranch = null;
            AppViewGroup secondBranch = null;
            object owen = null;

            AppViewGroup MakeBranch(object leafItem)
            {
                var branch = new AppViewGroup { Group = "Branch" };
                branch.GroupItems.Add(AppViewGroup.WithItems("Leaf", new[] { leafItem }));
                return branch;
            }

            RunOnUIThread.Execute(() =>
            {
                var people = MakeShapedPeople(); // Asha, Diego, Mei, Rafa, Ines, Owen
                owen = people[5];
                platform = new AppViewGroup { Group = "Platform" };
                firstBranch = MakeBranch(people[1]);
                secondBranch = MakeBranch(people[3]);
                platform.GroupItems.Add(firstBranch);
                platform.GroupItems.Add(secondBranch);
                var groups = new AppObservableVector<object>();
                groups.Add(platform);
                tableView = CreateGroupedTable();
                tableView.SetInitialGroupExpansionByKey("Leaf", false);
                tableView.ItemsSource = new AppCollectionView(people.Cast<object>(), groups);
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.AreEqual(2, GetProjectedLabels(tableView, includeCount: false).Count(label => label == "#Leaf"),
                    "Precondition: both Branch/Leaf subtrees are shown (the Leaf key is ambiguous, so the entry does not apply).");
                tableView.CollapseGroup("Platform");
            });

            SettleLayout(tableView);

            // While hidden, the second subtree leaves; a new one takes its slot; then the first leaves.
            RunOnUIThread.Execute(() => platform.GroupItems.Remove(secondBranch));
            SettleLayout(tableView);
            RunOnUIThread.Execute(() => platform.GroupItems.Add(MakeBranch(owen)));
            SettleLayout(tableView);
            RunOnUIThread.Execute(() => platform.GroupItems.Remove(firstBranch));
            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                VerifySequence(new[] { "#Platform" }, GetProjectedLabels(tableView, includeCount: false), "precondition: Platform is collapsed");
                tableView.ExpandGroup("Platform");
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                VerifySequence(new[] { "#Platform", "#Branch", "#Leaf" }, GetProjectedLabels(tableView, includeCount: false),
                    "the new leaf, never shown, takes its initial state, not the history of the leaf below the slot its branch took");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies a group keyed by an object (matched by identity) that was shown and leaves the rows takes its initial expansion entry again when it comes back: its history is not kept once it leaves, since another key object could have its address by then.")]
        public void VerifyInitialGroupExpansionAppliesAgainToReturningObjectKeyGroup()
        {
            TableView tableView = null;
            AppObservableVector<object> groups = null;
            AppViewGroup lab = null;
            object asha = null;

            RunOnUIThread.Execute(() =>
            {
                var people = MakeShapedPeople(); // Asha, Diego, Mei, Rafa, Ines, Owen
                asha = people[0];
                var labKey = new InitialExpansionObjectKey("Lab");
                lab = AppViewGroup.WithItems(labKey, new[] { asha });
                groups = new AppObservableVector<object>();
                groups.Add(lab);
                groups.Add(AppViewGroup.WithItems("Studio", new object[] { people[4] }));
                tableView = CreateGroupedTable();
                tableView.SetInitialGroupExpansionByKey(labKey, false);
                tableView.ItemsSource = new AppCollectionView(people.Cast<object>(), groups);
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                VerifySequence(new[] { "#Lab", "#Studio", "Ines" }, GetProjectedLabels(tableView, includeCount: false),
                    "precondition: the Lab group starts collapsed from its entry");
                tableView.ExpandGroup(lab);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(GetProjectedLabels(tableView, includeCount: false).Contains("Asha"), "Precondition: ExpandGroup expands Lab.");
                groups.Remove(lab);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() => groups.Insert(0, lab));

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                VerifySequence(new[] { "#Lab", "#Studio", "Ines" }, GetProjectedLabels(tableView, includeCount: false),
                    "the returning Lab group takes its entry again");
            });
        }

        [TestMethod]
        [TestProperty("Description", "Verifies CollapseAllGroups made by app code while a new ItemsSource is adopted (a group getter), with the previous source grouped, collapses the new rows before they are first shown and wins over an initial expansion entry.")]
        public void VerifyBulkRequestDuringAdoptionAppliesToAdoptedRows()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                tableView = CreateGroupedTable();
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                Verify.IsTrue(GetProjectedLabels(tableView, includeCount: false).Contains("Diego"), "Precondition: the first source is grouped and expanded.");

                var people = MakeShapedPeople().Cast<object>().ToList();
                var roles = new AppObservableVector<object>();
                var reads = 0;
                foreach (var role in people.GroupBy(person => ((ShapedPerson)person).Role))
                {
                    var group = new HookedAppViewGroup(role.Key, role);
                    if (role.Key == "Designer")
                    {
                        group.OnGroupItemsRead = () =>
                        {
                            if (reads++ == 0)
                            {
                                tableView.CollapseAllGroups();
                            }
                        };
                    }
                    roles.Add(group);
                }

                tableView.SetInitialGroupExpansionByKey("Engineer", true);
                tableView.ItemsSource = new AppCollectionView(people, roles);

                Verify.IsTrue(reads > 0, "Precondition: the group getter ran while the ItemsSource was adopted.");
                Verify.AreEqual(-1, tableView.IndexOf(people.First(p => ((ShapedPerson)p).Name == "Asha")),
                    "The new rows take the bulk state requested while they were adopted.");
                Verify.AreEqual(-1, tableView.IndexOf(people.First(p => ((ShapedPerson)p).Name == "Diego")),
                    "The bulk request wins over Engineer's entry.");
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
                VerifySequence(new[] { "#Designer", "#Engineer", "#Architect" }, GetProjectedLabels(tableView, includeCount: false),
                    "every group of the new source starts collapsed"));
        }

        [TestMethod]
        [TestProperty("Description", "Verifies an entry changed by app code while the ItemsSource is adopted, after a first build that a replacement of the view's groups superseded, applies to the rows the adoption shows.")]
        public void VerifyInitialGroupExpansionChangedAfterGroupsReplacedDuringAdoptionApplies()
        {
            TableView tableView = null;

            RunOnUIThread.Execute(() =>
            {
                var people = MakeShapedPeople().Cast<object>().ToList();
                AppCollectionView view = null;
                var replaced = false;
                var changed = false;

                // The groups the adoption reads last: reading Designer's items changes Engineer's entry.
                var replacement = new AppObservableVector<object>();
                foreach (var role in people.GroupBy(person => ((ShapedPerson)person).Role))
                {
                    var group = new HookedAppViewGroup(role.Key, role);
                    if (role.Key == "Designer")
                    {
                        group.OnGroupItemsRead = () =>
                        {
                            if (!changed)
                            {
                                changed = true;
                                tableView.SetInitialGroupExpansionByKey("Engineer", true);
                            }
                        };
                    }
                    replacement.Add(group);
                }

                // The first groups: while the first build subscribes to Designer's items, the view replaces its groups.
                var first = new AppObservableVector<object>();
                foreach (var role in people.GroupBy(person => ((ShapedPerson)person).Role))
                {
                    var group = AppViewGroup.WithItems(role.Key, role);
                    if (role.Key == "Designer")
                    {
                        ((AppObservableVector<object>)group.GroupItems).VectorChangedAdded = () =>
                        {
                            if (!replaced)
                            {
                                replaced = true;
                                view.ReplaceGroups(replacement);
                            }
                        };
                    }
                    first.Add(group);
                }

                view = new AppCollectionView(people, first);
                tableView = CreateGroupedTable();
                tableView.SetInitialGroupExpansionByKey("Engineer", false);
                tableView.ItemsSource = view;

                Verify.IsTrue(replaced, "Precondition: the view replaced its groups during the first build.");
                Verify.IsTrue(changed, "Precondition: the entry changed while the replacement groups were read.");
                Verify.IsTrue(tableView.IndexOf(people.First(p => ((ShapedPerson)p).Name == "Diego")) >= 0,
                    "The entry current when the adoption built its last rows applies: Engineer is expanded.");
                LoadContent(tableView);
            });

            SettleLayout(tableView);

            RunOnUIThread.Execute(() =>
            {
                VerifySequence(new[] { "#Designer", "Asha", "Ines", "#Engineer", "Diego", "Rafa", "Owen", "#Architect", "Mei" },
                    GetProjectedLabels(tableView, includeCount: false), "Engineer starts expanded");
            });
        }

        #endregion
    }

    // A group key matched by object identity: neither a scalar value nor a Key property.
    internal sealed partial class InitialExpansionObjectKey
    {
        public InitialExpansionObjectKey(string name) { Name = name; }

        public string Name { get; }

        public override string ToString() => Name;
    }

    // A column whose cells run app code (OnNextMeasure) from inside their measure.
    internal sealed partial class InitialExpansionLayoutHookColumn : TableViewColumn
    {
        public Action OnNextMeasure { get; set; }

        protected override FrameworkElement GenerateElementCore(object dataItem)
        {
            return new InitialExpansionMeasureHookGrid(this) { Children = { new TextBlock { Text = "L" } } };
        }

        internal void OnCellMeasure()
        {
            var action = OnNextMeasure;
            OnNextMeasure = null;
            action?.Invoke();
        }
    }

    internal sealed partial class InitialExpansionMeasureHookGrid : Grid
    {
        private readonly InitialExpansionLayoutHookColumn _column;

        public InitialExpansionMeasureHookGrid(InitialExpansionLayoutHookColumn column) { _column = column; }

        protected override global::Windows.Foundation.Size MeasureOverride(global::Windows.Foundation.Size availableSize)
        {
            _column.OnCellMeasure();
            return base.MeasureOverride(availableSize);
        }
    }

    // A key named through its Key property (ICustomPropertyProvider, the IGrouping idiom): app code that runs each time the
    // table reads it, counted in Reads. The test can change what it names.
    internal sealed partial class CountingGroupKey : ICustomPropertyProvider
    {
        public CountingGroupKey(string key) { Key = key; }

        public string Key { get; set; }

        public int Reads { get; private set; }

        public Type Type => typeof(CountingGroupKey);

        public ICustomProperty GetCustomProperty(string name)
        {
            Reads++;
            return name == "Key" ? new CountingGroupKeyProperty(this) : null;
        }

        public ICustomProperty GetIndexedProperty(string name, Type type) => null;

        public string GetStringRepresentation() => Key;

        public override string ToString() => Key;

        internal object ReadKey()
        {
            Reads++;
            return Key;
        }
    }

    internal sealed partial class CountingGroupKeyProperty : ICustomProperty
    {
        private readonly CountingGroupKey _owner;

        public CountingGroupKeyProperty(CountingGroupKey owner) { _owner = owner; }

        public Type Type => typeof(string);
        public string Name => "Key";
        public bool CanRead => true;
        public bool CanWrite => false;
        public object GetValue(object target) => _owner.ReadKey();
        public void SetValue(object target, object value) => throw new NotSupportedException();
        public object GetIndexedValue(object target, object index) => throw new NotSupportedException();
        public void SetIndexedValue(object target, object value, object index) => throw new NotSupportedException();
    }

    // An app's group that is not an ICollectionViewGroup: a vector of its items whose Key property (ICustomPropertyProvider)
    // names it. Its items never change.
    internal sealed partial class KeyedVectorGroup : global::Windows.Foundation.Collections.IObservableVector<object>, ICustomPropertyProvider
    {
        private readonly List<object> _items;

        public KeyedVectorGroup(string key, IEnumerable<object> items)
        {
            Key = key;
            _items = items.ToList();
        }

        public string Key { get; }

        // One group per role, in the order the roles first appear.
        internal static global::Windows.Foundation.Collections.IObservableVector<object> ByRole(IEnumerable<ShapedPerson> people)
        {
            var groups = new AppObservableVector<object>();
            foreach (var role in people.GroupBy(person => person.Role))
            {
                groups.Add(new KeyedVectorGroup(role.Key, role));
            }
            return groups;
        }

        public override string ToString() => Key;

        public Type Type => typeof(KeyedVectorGroup);
        public ICustomProperty GetCustomProperty(string name) => name == "Key" ? new KeyedVectorGroupKeyProperty(this) : null;
        public ICustomProperty GetIndexedProperty(string name, Type type) => null;
        public string GetStringRepresentation() => Key;

        public event global::Windows.Foundation.Collections.VectorChangedEventHandler<object> VectorChanged { add { } remove { } }

        public object this[int index]
        {
            get => _items[index];
            set => throw new NotSupportedException();
        }

        public int Count => _items.Count;
        public bool IsReadOnly => true;
        public int IndexOf(object item) => _items.IndexOf(item);
        public bool Contains(object item) => _items.Contains(item);
        public void CopyTo(object[] array, int arrayIndex) => _items.CopyTo(array, arrayIndex);
        public IEnumerator<object> GetEnumerator() => _items.GetEnumerator();
        global::System.Collections.IEnumerator global::System.Collections.IEnumerable.GetEnumerator() => GetEnumerator();
        public void Insert(int index, object item) => throw new NotSupportedException();
        public void RemoveAt(int index) => throw new NotSupportedException();
        public void Add(object item) => throw new NotSupportedException();
        public void Clear() => throw new NotSupportedException();
        public bool Remove(object item) => throw new NotSupportedException();
    }

    internal sealed partial class KeyedVectorGroupKeyProperty : ICustomProperty
    {
        private readonly KeyedVectorGroup _owner;

        public KeyedVectorGroupKeyProperty(KeyedVectorGroup owner) { _owner = owner; }

        public Type Type => typeof(string);
        public string Name => "Key";
        public bool CanRead => true;
        public bool CanWrite => false;
        public object GetValue(object target) => _owner.Key;
        public void SetValue(object target, object value) => throw new NotSupportedException();
        public object GetIndexedValue(object target, object index) => throw new NotSupportedException();
        public void SetIndexedValue(object target, object value, object index) => throw new NotSupportedException();
    }

    internal static class TableViewGroupingTestHelpers
    {
        internal static TableView CreateGroupedTable()
        {
            return CreateGroupedTable(MakeShapingView(MakeShapedPeople(), "Role").View);
        }

        // Tall enough that every header and row in these fixtures realizes, so TryGetElement never
        // legitimately returns null.
        internal static TableView CreateGroupedTable(object itemsSource)
            => CreateTableView(itemsSource, headers: new[] { "Name", "Role" }, width: 600, height: 800);

        // The text a group header renders for its CONTENT, whichever template produced it. Scoped to
        // the content presenter so the expander glyph - a private-use character in an icon TextBlock
        // - stays out of the comparison.
        internal static string HeaderText(TableView tableView, int index)
        {
            var header = GetGroupHeader(tableView, index);
            if (header == null)
            {
                return string.Empty;
            }

            var presenter = FindVisualChildrenByType<ContentPresenter>(header).FirstOrDefault();
            if (presenter == null)
            {
                Verify.Fail("A group header should host its content in a ContentPresenter.");
                return string.Empty;
            }

            return string.Concat(FindVisualChildrenByType<TextBlock>(presenter).Select(textBlock => textBlock.Text));
        }

        internal const string DefaultGroupHeaderKeyTextName = "TableViewGroupHeaderKeyText";
        internal const string DefaultGroupHeaderCountTextName = "TableViewGroupHeaderItemCountText";

        internal static void VerifyDefaultGroupHeaderText(TableViewGroupHeader header, string expectedKeyText, string context)
        {
            Verify.IsNotNull(header, $"The header must be realized ({context}).");
            var info = header?.Content as TableViewGroupInfo;
            Verify.IsNotNull(info, $"The header's Content must be its TableViewGroupInfo ({context}).");
            if (info == null)
            {
                return;
            }

            var presenter = FindVisualChildrenByType<ContentPresenter>(header).FirstOrDefault();
            var textBlocks = presenter == null ? new List<TextBlock>() : FindVisualChildrenByType<TextBlock>(presenter).ToList();
            var key = textBlocks.FirstOrDefault(textBlock => textBlock.Name == DefaultGroupHeaderKeyTextName);
            var count = textBlocks.FirstOrDefault(textBlock => textBlock.Name == DefaultGroupHeaderCountTextName);
            Verify.IsNotNull(key, $"The key TextBlock must be found by name ({context}).");
            Verify.IsNotNull(count, $"The count TextBlock must be found by name ({context}).");

            Verify.AreEqual(expectedKeyText, key?.Text, $"The header must show its group's key ({context}).");
            Verify.IsFalse(string.IsNullOrEmpty(info.ItemCountText), $"Precondition: the group has count text ({context}).");
            Verify.AreEqual(info.ItemCountText, count?.Text, $"The header must show its group's count text ({context}).");
        }

        // A marker the test can recognize, plus a binding that proves Content is the group info.
        internal static DataTemplate CreateMarkerTemplate(string marker) => (DataTemplate)XamlReader.Load(
            $@"<DataTemplate xmlns=""http://schemas.microsoft.com/winfx/2006/xaml/presentation"">
                   <StackPanel Orientation=""Horizontal"">
                       <TextBlock Text=""{marker}"" />
                       <TextBlock Text=""{{Binding KeyText}}"" />
                   </StackPanel>
               </DataTemplate>");
    }

    internal sealed class GroupKeyBracketConverter : IValueConverter
    {
        public object Convert(object value, Type targetType, object parameter, string language) => $"[{value}]";

        public object ConvertBack(object value, Type targetType, object parameter, string language) => value;
    }
}
