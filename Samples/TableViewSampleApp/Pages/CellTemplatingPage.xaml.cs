// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Collections.ObjectModel;
using System.ComponentModel;
using System.Globalization;
using Microsoft.UI.Xaml;
using Microsoft.UI.Xaml.Controls;
using Microsoft.UI.Xaml.Controls.Tabular;
using Microsoft.UI.Xaml.Data;
using Microsoft.UI.Xaml.Input;
using Microsoft.UI.Xaml.Media;
using TableViewSampleApp.Data;
using TableViewSampleApp.Helpers;
using TableViewSampleApp.Models;
using TableViewSampleApp.Templates;
using Windows.System;

namespace TableViewSampleApp.Pages;

/// <summary>
/// Cell templating: TableViewTemplateColumn cells that are read-only visuals (avatar, chip) or
/// two-way bound editors (CheckBox, TextBox, date and time pickers, ComboBox, Button + Flyout),
/// an app-owned edit-on-demand Role cell (F2 / double-tap), the templates shared from
/// Templates\PersonCellTemplates.xaml, and a run-time CellTemplate swap.
/// </summary>
public sealed partial class CellTemplatingPage : SamplePageBase
{
    public CellTemplatingPage()
    {
        // <snippet>
        Source = new CollectionViewSource { Source = People };     // created once; TableView shows its View
        InitializeComponent();
        // </snippet>
        InitializeSample(Status, Shaping.Attach(PeopleTable, Source));

        // <snippet>
        // TableView has no edit gesture, so F2 reaches this handledEventsToo handler.
        PeopleTable.AddHandler(KeyDownEvent, new KeyEventHandler(OnTableKeyDown), handledEventsToo: true);
        // </snippet>

        // The editors are two-way bound; the page only observes the model to report each commit.
        TrackItems(People, OnPersonChanged);
        TrackLifetime(
            () => PersonCellTemplates.DetailsOpened += OnDetailsOpened,
            () => PersonCellTemplates.DetailsOpened -= OnDetailsOpened);
    }

    // <snippet>
    public ObservableCollection<Person> People { get; } = PersonData.Take(40);
    // </snippet>

    // <snippet>
    public CollectionViewSource Source { get; }
    // </snippet>

    // ---- Join date editor: swap the column's CellTemplate at run time -----------------------

    // <snippet>
    private void OnJoinDateEditorChanged(object sender, SelectionChangedEventArgs e)
    {
        // Fires during InitializeComponent (SelectedIndex="0"), when the XAML already shows the // snippet:skip
        // compact editor and the column is not attached to the table yet. // snippet:skip
        if (JoinDateColumn is null || !IsLoaded) // snippet:skip
        { // snippet:skip
            return; // snippet:skip
        } // snippet:skip

        var full = (string)((ComboBoxItem)((ComboBox)sender).SelectedItem).Tag == "datepicker";
        var resources = Application.Current.Resources;
        JoinDateColumn.CellTemplate = (DataTemplate)resources[full ? "JoinDatePickerTemplate" : "JoinCalendarDateTemplate"];
        JoinDateColumn.Width = new GridLength((double)resources[full ? "ColWidthDatePicker" : "ColWidthCalendarDate"]);
        SetLastAction(full
            ? "Join date editor -> DatePicker (full, 310 px)"
            : "Join date editor -> CalendarDatePicker (compact, 170 px)");
    }
    // </snippet>

    // ---- Role: edit on demand -----------------------------------------------------------

    // <snippet>
    private Person? _editingRole;

    public static Visibility CollapsedWhen(bool value) => value ? Visibility.Collapsed : Visibility.Visible;

    private void OnTableKeyDown(object sender, KeyRoutedEventArgs e)
    {
        // The focused cell's row, else the selected row.
        if (e.Key == VirtualKey.F2
            && ((e.OriginalSource as FrameworkElement)?.DataContext as Person ?? PeopleTable.SelectedItem as Person) is { } person)
        {
            e.Handled = true;
            BeginRoleEdit(person);
        }
    }

    private void OnRoleCellDoubleTapped(object sender, DoubleTappedRoutedEventArgs e)
    {
        if (((FrameworkElement)sender).DataContext is Person person)
        {
            e.Handled = true;
            BeginRoleEdit(person);
        }
    }

    private void BeginRoleEdit(Person person)
    {
        if (person.IsEditingRole)
        {
            return;
        }

        if (_editingRole is { } previous)
        {
            CommitRoleEdit(previous, editor: null);
        }

        _editingRole = person;
        person.PendingRole = person.Role;
        person.IsEditingRole = true;    // x:Load realizes the TextBox
        SetLastAction(string.Format(CultureInfo.CurrentCulture, "Editing the role of {0}. Enter commits, Esc cancels.", person.FullName));
    }

    private void OnRoleBoxLoaded(object sender, RoutedEventArgs e)
    {
        var box = (TextBox)sender;
        box.Focus(FocusState.Programmatic);
        box.SelectAll();
    }

    // Preview: Enter and Esc are claimed before TableView's own cell keys see them.
    private void OnRoleBoxPreviewKeyDown(object sender, KeyRoutedEventArgs e)
    {
        if (((FrameworkElement)sender).DataContext is not Person person)
        {
            return;
        }

        if (e.Key == VirtualKey.Enter)
        {
            e.Handled = true;
            CommitRoleEdit(person, (TextBox)sender);
        }
        else if (e.Key == VirtualKey.Escape)
        {
            e.Handled = true;
            if (!EndRoleEdit(person, (TextBox)sender))
            {
                return;
            }

            SetLastAction(string.Format(CultureInfo.CurrentCulture, "Cancelled the role edit; {0} is still {1}", person.FullName, person.Role));
        }
    }

    private void OnRoleBoxLostFocus(object sender, RoutedEventArgs e)
    {
        // Focus that moved into a popup (the TextBox's context menu, the error tip) comes back.
        if (((FrameworkElement)sender).DataContext is Person person && !IsFocusInPopup((UIElement)sender))
        {
            CommitRoleEdit(person, editor: null);
        }
    }

    private void OnRoleBoxTextChanged(object sender, TextChangedEventArgs e) => RoleErrorTip.IsOpen = false;

    // editor is the TextBox for Enter, which keeps the editor open on invalid input; null for
    // focus loss, which has nowhere to keep it open and discards the invalid value instead.
    private void CommitRoleEdit(Person person, TextBox? editor)
    {
        if (!person.IsEditingRole || !ReferenceEquals(person, _editingRole))
        {
            return;
        }

        var role = person.PendingRole.Trim();
        if (role.Length == 0 && editor is not null)
        {
            RoleErrorTip.Target = editor;
            RoleErrorTip.IsOpen = true;
            SetLastAction("Role can't be empty. Type a role and press Enter, or press Esc to keep the current one.");
            return;
        }

        if (!EndRoleEdit(person, editor))
        {
            return;
        }

        if (role.Length > 0 && role != person.Role)
        {
            person.Role = role;         // OnPersonChanged reports it; a Role sort re-sorts on it
            return;
        }

        SetLastAction(role.Length == 0
            ? string.Format(CultureInfo.CurrentCulture, "Discarded an empty role; {0} is still {1}", person.FullName, person.Role)
            : string.Format(CultureInfo.CurrentCulture, "Role unchanged for {0}", person.FullName));
    }

    private bool EndRoleEdit(Person person, TextBox? editor)
    {
        _editingRole = null;
        RoleErrorTip.IsOpen = false;
        if (editor is not null && !TryFocusRowOf(editor))
        {
            _editingRole = person;
            return false;
        }

        person.IsEditingRole = false;
        return true;
    }
    // </snippet>

    private static bool TryFocusRowOf(DependencyObject element)
    {
        for (DependencyObject? node = element; node is not null; node = VisualTreeHelper.GetParent(node))
        {
            if (node is TableViewRow row)
            {
                // The Role wrapper becomes inactive again when its editor unloads.
                var wasTabStop = row.IsTabStop;
                row.IsTabStop = true;
                if (row.Focus(FocusState.Keyboard)
                    && row.XamlRoot is { } root
                    && ReferenceEquals(FocusManager.GetFocusedElement(root), row))
                {
                    return true;
                }

                row.IsTabStop = wasTabStop;
                return false;
            }
        }

        return false;
    }

    private static bool IsFocusInPopup(UIElement element)
    {
        if (element.XamlRoot is null || FocusManager.GetFocusedElement(element.XamlRoot) is not DependencyObject focused)
        {
            return false;
        }

        foreach (var popup in VisualTreeHelper.GetOpenPopupsForXamlRoot(element.XamlRoot))
        {
            for (var node = focused; node is not null; node = VisualTreeHelper.GetParent(node))
            {
                if (ReferenceEquals(node, popup.Child))
                {
                    return true;
                }
            }
        }

        return false;
    }

    private void OnEditRoleClick(object sender, RoutedEventArgs e)
    {
        if (PeopleTable.SelectedItem is not Person person)
        {
            SetLastAction("No row selected.");
            return;
        }

        var index = PeopleTable.IndexOf(person);
        if (index >= 0)
        {
            PeopleTable.StartBringItemIntoView(index, null);
        }

        BeginRoleEdit(person);
    }

    // ---- In-cell edits ------------------------------------------------------------------

    private void OnPersonChanged(object? sender, PropertyChangedEventArgs e)
    {
        if (sender is not Person person || IsBulkUpdating)
        {
            return;
        }

        switch (e.PropertyName)
        {
            case nameof(Person.IsActive):
                ReapplyIfGroupedOn(e.PropertyName);
                SetLastAction(string.Format(CultureInfo.CurrentCulture, "Active -> {0} for {1}", person.IsActive ? "checked" : "unchecked", person.FullName));
                break;
            case nameof(Person.JoinDate):
                SetLastAction(string.Format(CultureInfo.CurrentCulture, "Join date -> {0:d} for {1}", person.JoinDate, person.FullName));
                break;
            case nameof(Person.ShiftStart):
                SetLastAction(string.Format(CultureInfo.CurrentCulture, "Shift start -> {0:hh\\:mm} for {1}", person.ShiftStart, person.FullName));
                break;
            case nameof(Person.Role):
                SetLastAction(string.Format(CultureInfo.CurrentCulture, "Role -> {0} for {1}", person.Role, person.FullName));
                break;
            case nameof(Person.Notes):
                SetLastAction(string.Format(CultureInfo.CurrentCulture, "Notes -> \"{0}\" for {1}", person.Notes, person.FullName));
                break;
            case nameof(Person.Office):
            case nameof(Person.Department):
                ReapplyIfGroupedOn(e.PropertyName);
                SetLastAction(string.Format(CultureInfo.CurrentCulture, "{0} -> {1} for {2}",
                    e.PropertyName, e.PropertyName == nameof(Person.Office) ? person.Office : person.Department, person.FullName));
                break;
        }
    }

    private void OnDetailsOpened(object? sender, Person person) =>
        SetLastAction(string.Format(CultureInfo.CurrentCulture, "Opened the details flyout for {0}", person.FullName));

    // ---- Actions ------------------------------------------------------------------------

    private void OnCheckAllActiveClick(object sender, RoutedEventArgs e) => SetAllActive(true);

    private void OnUncheckAllActiveClick(object sender, RoutedEventArgs e) => SetAllActive(false);

    private void SetAllActive(bool isActive)
    {
        using (BeginBulkUpdate())
        {
            foreach (var person in People)
            {
                person.IsActive = isActive;
            }
        }

        ReapplyIfGroupedOn(nameof(Person.IsActive));
        SetLastAction(string.Format(CultureInfo.CurrentCulture, "{0} all {1:N0} rows", isActive ? "Checked Active on" : "Unchecked Active on", People.Count));
    }

    private void OnChangeDepartmentClick(object sender, RoutedEventArgs e)
    {
        if (PeopleTable.SelectedItem is not Person person)
        {
            SetLastAction("No row selected.");
            return;
        }

        var from = person.Department;
        var to = SampleShaping.Next(PersonData.Departments, person.Department);
        using (BeginBulkUpdate())
        {
            person.Department = to;
        }

        // Grouping reads the value when the view refreshes, so the control cannot re-bucket the row
        // on PropertyChanged; refresh the view when the grouped-on value changed.
        ReapplyIfGroupedOn(nameof(Person.Department));
        SetLastAction(string.Format(CultureInfo.CurrentCulture, "Moved {0} from {1} to {2}", person.FullName, from, to));
    }

    private void OnOpenDetailsClick(object sender, RoutedEventArgs e)
    {
        if (PeopleTable.SelectedItem is not Person person)
        {
            SetLastAction("No row selected.");
            return;
        }

        // Success is reported by OnDetailsOpened.
        if (!PersonCellTemplates.TryOpenDetails(PeopleTable, person))
        {
            SetLastAction(string.Format(CultureInfo.CurrentCulture, "The row for {0} is not realized; scroll to it first.", person.FullName));
        }
    }
}
