# CollectionViewSource shaping (sort, filter, group)

Status: **experimental API (`Feature_ExperimentalApi`).** Controls that depend on it leave experimental with it; see
"Consumers" and "Remaining work before leaving experimental".

`CollectionViewSource` (CVS) gains WPF's data shaping: sorting, filtering, grouping and live shaping, done by the view
it creates. WPF's `CollectionViewSource` and `ListCollectionView` are the baseline: names and behavior match WPF
unless "WPF baseline and parity" lists a deviation and its reason. This closes the gap GitHub issue
[#4307](https://github.com/microsoft/microsoft-ui-xaml/issues/4307) ("WPF Gap: CollectionViewSource doesn't support
all WPF scenarios") describes, and follows API review feedback that `CollectionViewSource` should filter, sort and
group, closer to WPF.

## Goals

- Add WPF's `SortDescriptions`, `GroupDescriptions` and `Filter` to the framework `CollectionViewSource` (CVS).
- Make it strictly opt-in. With no descriptor and no `Filter`, `View` is created by the same code as before (it
  only additionally answers `ICollectionViewShaping`; see "Behavior").
- Produce standard `ICollectionView` / `ICollectionViewGroup` output, so existing `ItemsControl`s (ListView,
  GridView, SemanticZoom) work unchanged and any control can consume the same contract (see "Consumers").

## API sketch

All new API is in `Microsoft.UI.Xaml.Data`, in `Microsoft.UI.Xaml.dll`, and is `[feature(Feature_ExperimentalApi)]`.

```idl
// WPF's ListSortDirection and System.StringComparison, renamed (see "Naming").
[contract(Microsoft.UI.Xaml.WinUIContract, 12)] [feature(Feature_ExperimentalApi)]
enum CollectionViewSortDirection { Ascending, Descending };

[contract(Microsoft.UI.Xaml.WinUIContract, 12)] [feature(Feature_ExperimentalApi)]
enum CollectionViewStringComparison
{ CurrentCulture, CurrentCultureIgnoreCase, InvariantCulture, InvariantCultureIgnoreCase, Ordinal, OrdinalIgnoreCase };

[contract(Microsoft.UI.Xaml.WinUIContract, 12)] [feature(Feature_ExperimentalApi)]
delegate Boolean CollectionViewFilter(Object item);

// Negative, zero or positive as x sorts before, with or after y (WPF ListCollectionView.CustomSort).
[contract(Microsoft.UI.Xaml.WinUIContract, 12)] [feature(Feature_ExperimentalApi)]
delegate Int32 CollectionViewComparer(Object x, Object y);

// WPF's SortDescription (a struct there). Settable until a SortDescriptions collection holds it; then a change throws,
// through the setters and through the property system (markup, a binding).
[contract(Microsoft.UI.Xaml.WinUIContract, 12)] [feature(Feature_ExperimentalApi)]
runtimeclass SortDescription : Microsoft.UI.Xaml.DependencyObject
{
    SortDescription();
    SortDescription(String propertyName, CollectionViewSortDirection direction);
    String PropertyName;
    CollectionViewSortDirection Direction;
};

// WPF's System.ComponentModel.GroupDescription. Derive from it for custom grouping. As in WPF, GroupNameFromItem and
// NamesMatch are public, so any view can group by a description; they call the protected *Core overridables (the
// AutomationPeer pattern: GetName / GetNameCore).
[contract(Microsoft.UI.Xaml.WinUIContract, 12)] [feature(Feature_ExperimentalApi)]
unsealed runtimeclass GroupDescription : Microsoft.UI.Xaml.DependencyObject, INotifyPropertyChanged
{
    protected GroupDescription();
    IObservableVector<Object> GroupNames { get; };                     // read-only DependencyProperty: explicit groups,
                                                                       // first, in order, kept when empty
    IObservableVector<SortDescription> SortDescriptions { get; };      // group order (Name/Key, ItemCount)
    CollectionViewComparer CustomSort;                                 // compares two groups of the view
    Object GroupNameFromItem(Object item, Int32 level, String culture);   // culture = view's Culture
    Boolean NamesMatch(Object groupName, Object itemName);
    overridable Object GroupNameFromItemCore(Object item, Int32 level, String culture);   // protected
    overridable Boolean NamesMatchCore(Object groupName, Object itemName);              // protected; default Object.Equals
    protected void OnPropertyChanged(PropertyChangedEventArgs e);                       // raises PropertyChanged; regroups
                                                                                        // the framework views using it
};

[contract(Microsoft.UI.Xaml.WinUIContract, 12)] [feature(Feature_ExperimentalApi)]
runtimeclass PropertyGroupDescription : GroupDescription
{
    PropertyGroupDescription();
    PropertyGroupDescription(String propertyName);
    PropertyGroupDescription(String propertyName, IValueConverter converter);
    PropertyGroupDescription(String propertyName, IValueConverter converter, CollectionViewStringComparison stringComparison);
    String PropertyName;
    IValueConverter Converter;                                         // Convert(value, Object, level, culture), as in WPF
    CollectionViewStringComparison StringComparison;                   // Ordinal unless set
};

[contract(Microsoft.UI.Xaml.WinUIContract, 12)] [feature(Feature_ExperimentalApi)]
delegate void FilterEventHandler(Object sender, FilterEventArgs e);

[contract(Microsoft.UI.Xaml.WinUIContract, 12)] [feature(Feature_ExperimentalApi)]
runtimeclass FilterEventArgs
{
    Object Item { get; };
    Boolean Accepted;        // true when raised
};

runtimeclass CollectionViewSource : DependencyObject
{
    // ...existing members unchanged...

    [contract(Microsoft.UI.Xaml.WinUIContract, 12)] [feature(Feature_ExperimentalApi)]
    [interface_name("Microsoft.UI.Xaml.Data.ICollectionViewSourceFeature_ExperimentalApi")]
    {
        IObservableVector<SortDescription> SortDescriptions { get; };     // read-only DependencyProperty: markup fills it
        IObservableVector<GroupDescription> GroupDescriptions { get; };   // read-only DependencyProperty
        CollectionViewComparer CustomSort;
        String Culture;                                    // DependencyProperty; BCP-47 tag; empty = user locale
        Boolean IsLiveSortingRequested;                    // DependencyProperties, as in WPF
        Boolean IsLiveFilteringRequested;
        Boolean IsLiveGroupingRequested;
        IObservableVector<String> LiveSortingProperties { get; };          // read-only DependencyProperties
        IObservableVector<String> LiveFilteringProperties { get; };
        IObservableVector<String> LiveGroupingProperties { get; };
        event FilterEventHandler Filter;                   // WPF's CollectionViewSource.Filter event
        void Refresh();
        Windows.Foundation.IClosable DeferRefresh();
        static DependencyProperty CultureProperty { get; };
        static DependencyProperty IsLiveSortingRequestedProperty { get; };
        static DependencyProperty IsLiveFilteringRequestedProperty { get; };
        static DependencyProperty IsLiveGroupingRequestedProperty { get; };
    }
};

// Shaping capability of an ICollectionView, which it requires. Optional for a view, like ICollectionViewFactory or
// ISupportIncrementalLoading. The view a CollectionViewSource creates over a vector implements it, and so can an
// app's own view (see "Extensibility").
[contract(Microsoft.UI.Xaml.WinUIContract, 12)] [feature(Feature_ExperimentalApi)]
interface ICollectionViewShaping requires ICollectionView
{
    IObservableVector<SortDescription> SortDescriptions { get; };
    IObservableVector<GroupDescription> GroupDescriptions { get; };
    CollectionViewFilter Filter;                           // WPF ICollectionView.Filter
    void Refresh();
    Windows.Foundation.IClosable DeferRefresh();
    CollectionViewComparer CustomSort;
    Object SourceCollection { get; };                      // WPF ICollectionView.SourceCollection
    String Culture;                                        // WPF CollectionView.Culture, as a language tag
    Boolean CanSort { get; };                              // WPF ICollectionView.CanSort / CanFilter / CanGroup;
    Boolean CanFilter { get; };                            // true on the framework's view
    Boolean CanGroup { get; };
};

// What WPF's CollectionViewGroup adds to ICollectionViewGroup, as an interface the groups of a view implement: the
// computed groups of a shaping view and the groups of an IsSourceGrouped view (always bottom level). WPF's Name and
// Items are ICollectionViewGroup.Group and GroupItems (and, for bindings, the group's Name and Items properties).
[contract(Microsoft.UI.Xaml.WinUIContract, 12)] [feature(Feature_ExperimentalApi)]
interface ICollectionViewGroup2 requires ICollectionViewGroup
{
    Int32 ItemCount { get; };                              // leaves; the computed group raises PropertyChanged for it
    Boolean IsBottomLevel { get; };
};

// WPF's ICollectionViewLiveShaping. A view a CollectionViewSource creates over a vector implements it.
[contract(Microsoft.UI.Xaml.WinUIContract, 12)] [feature(Feature_ExperimentalApi)]
interface ICollectionViewLiveShaping
{
    Boolean CanChangeLiveSorting { get; };                 // true
    Boolean CanChangeLiveFiltering { get; };               // true
    Boolean CanChangeLiveGrouping { get; };                // true
    Windows.Foundation.IReference<Boolean> IsLiveSorting;  // WPF bool?; never null here, setting null throws
    Windows.Foundation.IReference<Boolean> IsLiveFiltering;
    Windows.Foundation.IReference<Boolean> IsLiveGrouping;
    Windows.Foundation.Collections.IObservableVector<String> LiveSortingProperties { get; };   // empty: SortDescriptions'
    Windows.Foundation.Collections.IObservableVector<String> LiveFilteringProperties { get; }; // empty: none
    Windows.Foundation.Collections.IObservableVector<String> LiveGroupingProperties { get; };  // empty: PropertyGroupDescriptions'
};
```

## WPF baseline and parity

WPF is the baseline. Each WPF member and behavior is **Match** (same name and behavior), **Deviate** (a better design
for a WinRT, reference-counted, single-threaded view, or a shipped WinUI contract that must not change, with the
reason; a difference without such a reason says "Known gap" and names its follow-up), **Skip** (no sound use in
WinUI) or **WinUI-only** (no WPF counterpart). The rule: match WPF where its design is sound here and performs well;
deviate where it would be unsafe for the GC, contradict a shipped WinUI contract, or put one consumer's state into a
view other consumers share.

| WPF member or behavior | WinUI | Decision | Why |
|---|---|---|---|
| **Rules and how the CVS applies them** | | | |
| `CollectionViewSource.SortDescriptions` (`SortDescriptionCollection` of `SortDescription` structs) | `IObservableVector<SortDescription>` of `SortDescription : DependencyObject`, a read-only `DependencyProperty` | Deviate (type) | Filled in markup (`<CollectionViewSource.SortDescriptions><SortDescription PropertyName="Name"/>`) or code. WinRT structs cannot be created and filled in markup, so the description is a `DependencyObject` (as WinUI's `Setter` and `Binding` are); like WPF's struct it is sealed once a `SortDescriptions` collection holds it, after which a change throws. |
| `SortDescription` value equality (a struct) | Identity: `SortDescriptions.Contains(new SortDescription("Name", ...))` and `IndexOf` fail where WPF's struct matches | Deviate | It is a `DependencyObject`; find a level by its `PropertyName`. |
| Descriptors are free-threaded (`SortDescription` struct, `GroupDescription`) | `SortDescription` and `GroupDescription` are UI-thread `DependencyObject`s | Deviate | They are filled and bound in markup: `SortDescription.PropertyName` / `Direction` and `PropertyGroupDescription.PropertyName` / `StringComparison` take `{Binding}`s, and `GroupDescription.GroupNames` / `SortDescriptions` are read-only `DependencyProperty` collections that markup fills; bindings and `DependencyProperty`s need a `DependencyObject`, which is UI-thread affine (WinUI's `Setter` is the same). A free-threaded class could not be bound. See "Descriptors are UI-thread objects" under "Known risks". |
| `ListSortDirection` | `CollectionViewSortDirection` | Deviate (name) | Same values. Renamed with `CollectionViewStringComparison` (see "Naming"). |
| `CollectionViewSource.GroupDescriptions` (`ObservableCollection<GroupDescription>`) | `IObservableVector<GroupDescription>`, a read-only `DependencyProperty` | Match | Markup or code. Several descriptions nest groups. |
| `ICollectionView.Filter` (`Predicate<object>`) | `ICollectionViewShaping.Filter` (`CollectionViewFilter`) | Deviate (type) | `Predicate<object>` is not a WinRT type, so the delegate is WinUI's own; a C# lambda compiles unchanged, `new Predicate<object>(...)` does not. On the view; the CVS has no `Filter` property (WPF's does not either). Set on `cvs.View`, it stays with that view until the CVS copies its rules into it again (any CVS rule change), which sets it to the `Filter` event's wrapper or null, as WPF's `ApplyPropertiesToView` does (next rows); a view the CVS creates next (a new `Source`) starts without it, and a view the CVS replaced keeps it. |
| `CollectionViewSource.Filter` event (`FilterEventHandler`, `FilterEventArgs.Item` / `Accepted`) | `CollectionViewSource.Filter` event (`FilterEventHandler`, `FilterEventArgs`) | Match | `Accepted` starts `true`, each handler may change it, and adding or removing a handler refilters (in C#, only the first added and the last removed; see the C# row). A CVS whose only rule is a handler shapes its view. It can be hooked in markup (`<CollectionViewSource Filter="OnFilter">`). |
| A `Filter` handler stays added when applying it throws (`CannotFilterView`, a handler that throws) | A handler whose add fails (the view cannot filter, or filtering with it throws) is removed again, the view filters without it, and the error is thrown | Deviate | A WinRT `add` that fails returns no token, so the caller could not remove the handler; .NET can remove a delegate without one. |
| `ApplyPropertiesToView` sets `view.Filter` to the event's wrapper (null without handlers), replacing a predicate set on the view | The same, for the framework's view and a factory's: each copy sets `view.Filter` to the CVS's wrapper while it has `Filter` handlers, else to null, replacing a `Filter` set on the view | Match | One mechanism for every view: the view filters through its `Filter` delegate only. A `Filter` set on the view takes effect at once and lasts until the CVS's next rule change; adding or removing a handler writes the wrapper again, so the view filters again (in C#, only the first added and the last removed; next row). |
| Adding or removing any `Filter` handler re-applies the rules and refilters | The same for C++/WinRT handlers and for the first-added and last-removed C# handler. Another C# handler runs (or stops running) at once for items filtered afterwards, but items already filtered are re-evaluated only at the next `Refresh()` or other CVS rule change | Deviate | C# projection constraint: the projection registers one native handler per event and combines the rest itself, so the CVS is told only about the first added and the last removed. After adding or removing another C# handler, call `View.Refresh()`. |
| `ICollectionView.SortDescriptions` / `GroupDescriptions` / `Filter` | `ICollectionViewShaping` on the shaped `View` | Match | The view's own collections, reachable from `ItemsSource` alone: the CVS copies its descriptions into them, and an edit on the view stays on the view. |
| `ApplyPropertiesToView` copies the rules into the view (not shared) | The same (`CollectionViewSource::ApplyPropertiesToView`) | Match | The view owns its rules; a change on the view stays on it, and a new view starts from the CVS's rules (see "Architecture"). |
| `OnForwardedCollectionChanged` / `OnForwardedPropertyChanged` re-apply **every** rule on any change | Any CVS rule change (sort, `CustomSort`, group, `Filter` handlers, `Culture`, live shaping) copies every rule into the view, but raises no `Reset` when the view already has exactly the CVS's rules | Deviate (recompute) | The rules match WPF: a group or `Filter` handler change on the CVS replaces a sort set on the view. WPF also recomputes the view on every forwarded change (its copy always sets `view.Filter`, which refreshes); here a rule the view already has is not written again, and a change that leaves the view's rules as they are (or sets a CVS property to its current value) raises no `Reset`. Reason: in WinUI a `Reset` clears a synchronized `Selector`'s selection and the scroll position. `Refresh()` recomputes on request (see "Architecture"). |
| `EnsureView` and `ApplyPropertiesToView` return while the CVS is deferred; `EndDefer` creates the view and applies the rules | The same: while a CVS deferral is open, a new `Source`, `IsSourceGrouped` or `ItemsPath` does not create a view, `View` keeps the previous one (or null), and the last deferral's close creates the new view, copies every rule into it and publishes it once; rule changes made while deferred are recorded and copied when it closes | Match | The new view is published fully shaped and recomputes once; the previous view keeps its rules. |
| `ApplyPropertiesToView` applies the rules to any view (a factory's too) by its `CanSort` / `CanFilter` / `CanGroup`, and throws only when one says no | The same: a factory's view that implements `ICollectionViewShaping` gets the rules through that interface and `ICollectionViewLiveShaping`, by its `Can*` | Match | The `Filter` event becomes the view's `Filter` (a wrapper, as in WPF), and live shaping is copied only where `CanChangeLive*` is true (see "Extensibility"). |
| `CannotSortView` / `CannotGroupView` / `CannotFilterView` for a view that cannot apply a rule | A rule throws `InvalidOperationException` when the view's `CanSort` / `CanGroup` / `CanFilter` is false (`CustomSort` needs `CanSort`), on an `IsSourceGrouped` CVS over a source that is not a factory, and over a factory whose view does not implement `ICollectionViewShaping` | Match | That view cannot shape; the rule is an error rather than ignored. |
| `ApplyPropertiesToView` applies `Culture` only when it is not null | `Culture` is copied when it is not empty, or to clear one the CVS copied | Deviate | A WinRT `String` has no null, so empty is both "unset" and the user's locale; the CVS clears only a culture it copied itself (if the view still has it), so setting the CVS's `Culture` back to empty undoes its own copy without clearing a culture set on the view. A `Culture` set on the view directly stays the view's until the CVS's changes. |
| — (WPF's CVS has no `CustomSort`; it is set on the `ListCollectionView`) | `CollectionViewSource.CustomSort`, copied into the view | WinUI-only | So a CVS in code can sort with a comparer without reaching for its view. `cvs.CustomSort` is the CVS's own value; setting it to null clears only a comparer the CVS copied, not one set on the view. As on the view, it and `SortDescriptions` replace each other. Every new `Source` gets a new `View` here (no view cache, see the `GetViewRecord` row), so a comparer set on `View` is lost on each `Source` change; the CVS's carries over. |
| `ListCollectionView.CustomSort` (`IComparer`) | `ICollectionViewShaping.CustomSort` (`CollectionViewComparer` delegate) | Deviate (type) | A delegate, not an interface, so a C++/WinRT lambda or a C# method group works and nothing needs reflection (AOT-safe); markup cannot set it (decision 4 under "Design decisions and precedents"). As in WPF, setting it clears `SortDescriptions`, and adding a `SortDescription` clears it. Ties keep source order. A comparer that fails fails the change and leaves the view's items. |
| Sort ties: `Array.Sort` (unstable) leaves items that compare equal in no defined order | Ties keep source order | Deviate | A repeatable order: a `Refresh()` or a live restore does not reshuffle equal items. Every order this gives is one WPF could give, so no WPF code can depend on the difference. |
| `ICollectionView.Refresh()` | `CollectionViewSource.Refresh()` and `ICollectionViewShaping.Refresh()` | Match | `ICollectionView` is frozen, so the verb lives on CVS and on the opt-in view interface. |
| `ICollectionView.DeferRefresh()` → `IDisposable` | `DeferRefresh()` → `IClosable` on CVS and `ICollectionViewShaping` | Match (API), Deviate (scope) | Nested deferrals count; changes made while one is open (descriptors, `Filter`, `CustomSort`, `Culture`, live shaping, `Refresh`, source changes) recompute once, when the last closes. A CVS rule changed under a CVS deferral is copied into the view when the CVS's last deferral closes (still inside the view's deferral, so the view recomputes once); a deferral also open on the view delays that recompute until it closes. A new `View` asked for meanwhile is created and published at that close (previous row). C# `using` and C++/CX `delete` close it. An unclosed deferral defers forever, as in WPF. Two differences from WPF: a deferral on the CVS also defers its `View` (WPF's only holds back the CVS's copies), and source changes made under a deferral are applied by the one recompute at its close (WPF's view applies them one by one even while deferred). Reason: filling the source inside a deferral costs one recompute instead of one placement per item. Reading `View` inside a CVS deferral shows the output as of its start. |
| `ICollectionView.CanSort` / `CanFilter` / `CanGroup` | `ICollectionViewShaping.CanSort` / `CanFilter` / `CanGroup`; `true` on the framework's view | Match | Consumers ported from WPF (`DataGrid`) check them (see "Consumers"). |
| `ICollectionView.SourceCollection` (`IEnumerable`) | `ICollectionViewShaping.SourceCollection` (`Object`) | Match | The collection the view was created over (the CVS's `Source`, not a wrapper). `ICollectionView` is frozen, so it is on the shaping interface. |
| `CollectionView.Culture` / `CollectionViewSource.Culture` (`CultureInfo`; on the CVS a CLR property, settable in markup, not bindable) | `Culture` (`String`, a BCP-47 language tag): a `DependencyProperty` on CVS (`CultureProperty`), a property on `ICollectionViewShaping` | Deviate (type) | Strings sort with `CompareStringEx` in that locale; empty means the user's locale (next row). A `String` because `CultureInfo` is not a WinRT type; an invalid tag throws `ArgumentException` from the setter, and is undone (logged as a binding failure) when it comes from markup or a binding; a valid tag a property changed callback sets while it is undone is applied. Settable in markup as in WPF, and also bindable (a `DependencyProperty`, decision 4; WPF's is a CLR property). The CVS's value is its own, applied to each view it creates and to `View` when it changes. Changing it re-sorts. Group-name matching with `CurrentCulture*` uses the user's locale, as WPF uses `CultureInfo.CurrentCulture`. |
| A view without a `Culture` compares strings invariant (`SortFieldComparer`; only a default view takes the element's `xml:lang`) | Empty `Culture`: strings compare in the user's locale | Deviate | Locale-correct order for users of non-English locales (the order Explorer shows); for en-US the two orders are essentially the same. Porting: strings with non-ASCII or locale-sensitive characters (sv, da, lt, ...) may sort differently. No `Culture` value selects the invariant order; set a fixed tag (for example `en-US`) for an order that does not depend on the user's locale. |
| `Comparer.Default` throws `ArgumentException` on keys of different types | One total order over mixed key kinds | Deviate | WinRT values have no `IComparable`, and a view that throws on a mixed property is not useful (see "Comparison" under "Behavior"). |
| **Grouping** | | | |
| `PropertyGroupDescription.Converter` (`IValueConverter`) | `Converter` (settable; also a constructor parameter) | Match | `Convert(value, typeof(object), level, culture)`: the parameter is the boxed level (0 for the first description) and the language is the view's `Culture` (empty when unset, where WPF passes a null `CultureInfo`). A computed bucket (for example a date range) needs no model property. |
| `PropertyGroupDescription.StringComparison` (`System.StringComparison`, default `Ordinal`) | `StringComparison` of type `CollectionViewStringComparison` (settable; also a constructor parameter) | Deviate (name) | How string group names match (`String.Equals(name, name, comparison)`); other names use value equality. The group keeps the name of its first item. Default `Ordinal`. |
| `GroupDescription` (abstract), public `GroupNameFromItem(item, level, culture)` and `NamesMatch(groupName, itemName)` | `GroupDescription` (unsealed, protected constructor), public `GroupNameFromItem(Object, Int32, String culture)` and `NamesMatch`, which call the protected overridables `GroupNameFromItemCore` and `NamesMatchCore` | Deviate (shape) | As in WPF the methods are public, so any view (an app's `ICollectionViewShaping` view too) can ask a description for an item's group. WinRT overridables are protected, so an app overrides the `...Core` methods (`protected override object GroupNameFromItemCore(...)`), the `AutomationPeer.GetName` / `GetNameCore` pattern. The view calls them through the overrides interface, so a derived class decides each item's group at each level; its group names have no hash key, so they are matched with its `NamesMatch` (WPF looks them up in its name map first). A base `GroupDescription` that does not override `GroupNameFromItem` puts every item in a group named null (WPF's is abstract). `PropertyGroupDescription` is read natively, without a call through the ABI. |
| `GroupDescription : INotifyPropertyChanged`, `OnPropertyChanged` | `GroupDescription : INotifyPropertyChanged`; `protected void OnPropertyChanged(PropertyChangedEventArgs)` raises `PropertyChanged` | Match | `PropertyChanged` is raised for `PropertyName`, `Converter` and `StringComparison` (`PropertyGroupDescription`), and for `CustomSort`, `SortDescriptions` and `GroupNames`, as WPF raises them (except where nothing changed, next row); a subclass announces its own changes through `OnPropertyChanged`. A third-party `ICollectionViewShaping` view follows the descriptions it holds through the event, as WPF's views do; the framework's views are told directly, once per change. |
| `GroupDescription` raises `PropertyChanged` and the view regroups on every set, the same value included; setting `CustomSort` raises `SortDescriptions` whenever that collection exists (it is swapped for null); the first read of `SortDescriptions` raises it | Raised, and the views regrouped, only on an actual change: `PropertyName`, `Converter` and `StringComparison` are `DependencyProperty`s; setting the same `CustomSort` with no `SortDescriptions` to clear does nothing (as for `CollectionViewSource.CustomSort`); setting `CustomSort` raises `SortDescriptions` only when it removed descriptions; reading `SortDescriptions` raises nothing | Deviate | WinUI's `DependencyProperty` convention (a same-value set is not a change), which also avoids a regroup that changes nothing. `SortDescriptions` is a read-only `DependencyProperty` whose collection keeps its identity, so there is no swap to announce. Code that set a value again to regroup calls `Refresh()`. |
| `GroupDescription.GroupNames` (`ObservableCollection<object>`) | `GroupDescription.GroupNames` (`IObservableVector<Object>`), a read-only `DependencyProperty` | Match | Explicit groups exist when empty and stay when they empty; a change regroups; markup fills it (`<PropertyGroupDescription.GroupNames><x:Int32>3</x:Int32>...`). |
| With a group comparer, the explicit `GroupNames` groups are placed by it as they are created, and a new group among them (`Insert` scans from 0; ties go after) | The same: with a group order (`SortDescriptions` or `CustomSort`) the explicit groups are ordered with the others, `GroupNames` order breaking ties; without one they come first, in `GroupNames` order | Match | — |
| `GroupDescription.SortDescriptions` / `CustomSort` (WPF 4.5 group sorting) | `GroupDescription.SortDescriptions` and `CustomSort` | Match | Orders the groups at that level: `SortDescriptions` by a group property (`Name`/`Key`, `ItemCount`), `CustomSort` by comparing **two of the view's group objects**, as WPF passes `CollectionViewGroup`s: each answers `ICollectionViewGroup` (`GroupItems`), `ICollectionViewGroup2` (`ItemCount`, `IsBottomLevel`) and, through `ICustomPropertyProvider`, `Name`/`Key` (its `ICollectionViewGroup.Group` is the group itself, not the name), so a WPF comparer ports by casting to `ICollectionViewGroup2`. A top-level group is the object behind `CollectionGroups[i].Group`. They replace each other, a change regroups the views that use the description, and without a group order groups follow their first item. A group `CustomSort` compares a new group once, when it is created and still empty (`ItemCount` 0, on load and on a source change), as WPF's `FindIndex` does with its linear scan; group `SortDescriptions` on its name or key place the group once it is built (next row). Either way it does not move when its items change. |
| `FindIndex` places a group by a linear scan | Group `SortDescriptions` on the fixed keys (`Name`/`Key`) place a new group by binary search on keys read once | Match (result) | Same position, fewer compares (see "Performance"). |
| Group `SortDescriptions` on `ItemCount`: a group is placed when it is created (`ItemCount` 0) and never moves | Groups are ordered once their items are known; a group a source change starts is placed with its item counted (where a `Refresh()` places it, ties included); a change or live restore that leaves one group out of order moves that group (`ItemRemoved` + `ItemInserted` on its parent's list, its items on the view), and one that leaves several out of order, or whose move costs more than a recompute, recomputes (one `Reset`) | Deviate | WPF places a group when it is created (`ItemCount` 0) and never re-sorts, so its `ItemCount` order is meaningless. The move keeps the order correct at the cost of a move, not a `Reset`; currency follows its item. |
| `CollectionViewGroup.ItemCount` of an upper-level group counts its items as they are added while loading (`ChangeCounts` walks the parents) | The same: each item added while loading counts in every group above its bottom-level group; the leaves are still collected once, at the end | Match | A group `CustomSort` that compares upper-level groups by `ItemCount` during a recompute sees the items each holds so far, as in WPF. |
| `CollectionViewGroup` (abstract class: `Name`, `Items`, `ItemCount`, `IsBottomLevel`, `PropertyChanged`) | `ICollectionViewGroup2` (`ItemCount`, `IsBottomLevel`; `requires ICollectionViewGroup`) on every group, plus `INotifyPropertyChanged` on computed groups; `Name` and `Items` via `ICollectionViewGroup.Group` and `GroupItems` | Deviate | WinUI's shipped group contract is the `ICollectionViewGroup` interface, and a view's groups come from the framework's computed groups, `IsSourceGrouped` views and app views; an interface (`ICollectionViewGroup2`) can be answered by all of them, a class only by the first. A comparer casts to `ICollectionViewGroup2` where WPF's casts to `CollectionViewGroup`; bindings (`Name`, `ItemCount`, `Items`, `IsBottomLevel`) are unchanged. The name `CollectionViewGroup` is the framework's internal `IsSourceGrouped` group class. A "2" interface adds only what v1 lacks; `GetIids` lists it on every group that answers it. |
| `CollectionViewGroup.Name` | `Key` and `Name` on the group object (bindings); `ICollectionViewGroup.Group` (code) | Match | `Key` matches the `IGrouping<K,T>` idiom WinUI samples already use. `ICollectionViewGroup2` does not repeat it: `Group` already is the name. |
| `ICollectionView.Groups` (null while not grouping), the view kept when grouping starts or stops, `ItemsControl.IsGrouping` following it | `ICollectionView.CollectionGroups` of a shaping view: null while flat, else **one** `IObservableVector` for the view's lifetime; `PropertyChanged("CollectionGroups")` and then a `Reset` when grouping starts or stops | Match (view), Deviate (signal) | WinRT constraint: WinRT `ICollectionView` has no `GroupDescriptions` to watch. A regroup is one `Reset` of `CollectionGroups`, raised once the groups are complete, then one `Reset` of the view (WPF raises `Reset` on `Groups`). The null/non-null switch plus `PropertyChanged` is the signal (see "Grouping keeps the view"); consumers regroup the same `ItemsSource` (see "Consumers"). |
| Several `GroupDescriptions` (nested `CollectionViewGroup`s, `IsBottomLevel`, `Items`, `ItemCount`) | Multi-level groups | Match | Each group is an `ICollectionViewGroup` whose `GroupItems` are its subgroups (WPF `Items`) above the bottom level, else its items. `CollectionGroups` and the view's items stay single level (the view enumerates leaves, as WPF's does); how each control shows the levels is under "Consumers". Bindings see `Key`, `Name`, `Items`, `ItemCount` and `IsBottomLevel` on a group. |
| `GroupNameFromItem` returning an `ICollection` (item in several groups) | A group name that is iterable (`IBindableIterable`, `IIterable<Object>`, `IIterable<String>`; a string is not) puts the item in a group for each element; an empty collection in none | Match (groups), Deviate (notifications) | WPF tracks each item's groups and updates them incrementally; here, while any item is in several groups, a source change or live restore on the grouped view recomputes it (one `Reset`), which clears a synchronized `Selector`'s selection. Known gap: the view stores one group pointer per source item (`SetLeafGroup`); incremental tracking needs a list of groups per item, whose cost is not measured. Follow-up: measure it and track each item's groups before the API leaves experimental. |
| `PropertyGroupDescription.CompareNameAscending` / `CompareNameDescending` | `GroupDescription.SortDescriptions.Add(new SortDescription("Name", ...))` | Skip | The sort on `Name` reads each group's key once and orders groups by binary search; a static comparer delegate would be slower and adds statics the codegen has no precedent for on an instance class. |
| `ListCollectionView.GroupBySelector` | A `GroupDescription` subclass | Skip | Covers custom grouping without a delegate call per group; no consumer needs it. |
| `IsDataInGroupOrder`, `CompositeCollection` | — | Skip | No consumer needs them. |
| **Source changes, live shaping and incremental loading** | | | |
| `ListCollectionView` fine-grained `Add` / `Remove` / `Replace` | Incremental updates on **flat and grouped** shaped views | Match | Sort + filter + `CustomSort`, with or without groups. See "Source changes". |
| `ListCollectionView.AddItemToGroups` / `RemoveItemFromGroups` | Grouped incremental updates | Match | An item joins its bottom-level group at its sorted position; a group it starts is inserted among its siblings (by the group order, else before the first sibling whose first item sorts after it, as WPF's `FindIndex` with a seed); a group it empties is removed. |
| `Move` (one change) | `ItemRemoved` + `ItemInserted` | Deviate | WinRT vectors have no `Move`. |
| `CollectionChanged` from the view propagates an exception app code threw during a source change | The failure is reported to `Application.UnhandledException` and the view recomputes | Deviate | The view stays consistent (WPF's is left half-updated by an exception thrown mid-change), and `UnhandledException` is the framework's shipped route for failures in framework-raised callbacks; the source's other listeners still run (see "Exceptions in app code"). |
| A refresh from inside a refresh recurses (a handler that always refreshes overflows the stack) | Recorded and run once the work unwinds; stops after 8 rounds with `E_ILLEGAL_METHOD_CALL` | Deviate | The engine is native and iterates its own arrays; a nested recompute would reallocate them under the outer pass (a use-after-free in C++, where WPF gets managed exceptions at worst). So nested work is queued and runs after the outer pass, and the 8-round cap turns WPF's stack overflow (a process crash) into a catchable error. See "Reentrancy". |
| `ICollectionViewLiveShaping` (implemented by `ListCollectionView`) | `ICollectionViewLiveShaping`, implemented by the view a CVS creates over a vector | Match | See "Live shaping". A separate interface, as in WPF, rather than members on `ICollectionViewShaping`. |
| `CanChangeLiveSorting` / `CanChangeLiveFiltering` / `CanChangeLiveGrouping` | Same names | Match | Always `true`, as on `ListCollectionView`. |
| `IsLiveSorting` / `IsLiveFiltering` / `IsLiveGrouping` (`bool?`) | Same names, `IReference<Boolean>` | Match (values), Deviate (catch-up) | WPF's `bool?` is WinRT's `IReference<Boolean>` (C# sees `bool?`). As on `ListCollectionView` the value is never null and setting null throws (`ArgumentNullException` in WPF, `E_INVALIDARG` here); the nullable type is kept so a view that cannot tell (WPF's `null`) can implement the interface. Default `false`. Turning one on catches up on the changes the view did not follow and raises a `Reset` only if the order changed; WPF's setter rebuilds the view and always raises one. Reason: a `Reset` clears a synchronized `Selector`'s selection (forwarding row). |
| `LiveSortingProperties` / `LiveFilteringProperties` / `LiveGroupingProperties` (`ObservableCollection<string>`) | Same names, `IObservableVector<String>` | Match | Property paths. Empty sorting or grouping lists mean the `SortDescriptions`' or the `PropertyGroupDescription`s' properties (none with a `CustomSort`); filtering observes only the listed paths, as in WPF. A change rebuilds what is observed. |
| `CollectionViewSource.IsLiveSortingRequested` / `IsLiveFilteringRequested` / `IsLiveGroupingRequested` | Same names, `DependencyProperty`s | Match | Settable in markup and bindable. Applied to `View` when it is created and whenever they change, as WPF's `ApplyPropertiesToView` copies them; the CVS's own `Live*Properties` are copied into the view only while their feature is requested. |
| `CollectionViewSource.LiveSortingProperties` / `LiveFilteringProperties` / `LiveGroupingProperties` | Same names, read-only `DependencyProperty`s | Match | Filled in markup (`<x:String>`) or code. A change is applied to `View` (WPF `OnForwardedCollectionChanged`). |
| `CollectionViewSource.CanChangeLive*` / `IsLive*` (read-only DPs mirroring the view) | Read them from `View`'s `ICollectionViewLiveShaping` | Skip | They only mirror `View`'s values (always the CVS's own view here, always `true` for `CanChangeLive*`), and they can be added later without a breaking change if a consumer needs them. |
| `LiveShapingList` / `LiveShapingItem` (a binding per item and live property) | `VectorCollectionView::LiveShapingState` / `LiveShapingItem` / `LivePropertyObserver` | Match (role) | Each observer is a property path listener of the binding engine (a `{Binding}`'s), so `INotifyPropertyChanged` items (C# and C++), `ICustomPropertyProvider` items, `DependencyObject` properties and nested paths all work; one `PropertyChanged` handler per item covers plain names (see "Performance"). |
| Live restore at `DispatcherPriority.DataBind` (ahead of input and render) | The next turn of the XAML dispatcher (`RunAsync`), at normal priority | Deviate | Known gap, not a WinRT constraint (`DispatcherQueue` has a `High` priority): input queued ahead of the restore runs first, and the restore may land a frame later than WPF's. Follow-up: test whether an edit made in an input handler is restored before the next frame renders, and queue the restore at `DispatcherQueuePriority.High` if it is not. |
| `LiveSortingDensityThreshold`: insertion sort below 80% changed items, a `Reset` above | A cost model: moves while they cost less than twice a `Reset` (or fit 50 ms), else a re-sort with the fewest moves, or one `Reset` | Deviate | See "Live shaping". |
| — (WPF has no `ISupportIncrementalLoading`) | `HasMoreItems` and `LoadMoreItemsAsync` forwarded unchanged to the source | WinUI-only | See "Incremental loading". |
| **Currency** (WPF `ListCollectionView`, `CollectionView`; ours `VectorCollectionView_Currency.cpp`, see "Behavior") | | | |
| After a recompute: before first / after last kept, else the item followed, else the first | Same | Match | — |
| `CurrentChanging` on a recompute: one, non-cancelable, before recomputing | Same | Match | Handlers save state with the previous currency; selection does not flicker through "nothing". |
| Currency when the `Reset` is raised: already placed | Same | Match | A `VectorChanged` handler reads consistent currency. |
| A `Reset` handler moves the currency: kept (WPF's `Selector` reselects the current item) | Kept when it moved to an item (an app's `MoveCurrentTo`); overruled once, non-cancelable, when it moved before the first item | Deviate (before-first only) | WinUI's shipped `Selector` clears the selection when the view raises `Reset` and moves currency before the first item, where WPF's `Selector` reselects the item; without the overrule every sort would clear a synchronized `Selector`'s selection. Matching WPF here would mean changing the shipped `Selector`, so the view restores the WPF result instead. Any other move is the app's and stays; its own `CurrentChanged` is followed by the refresh's, which reports the final currency. |
| Order of the currency events: `CurrentChanged`, then `PropertyChanged` | `PropertyChanged`, then `CurrentChanged` | Deviate | `CollectionView`'s order, one order for every view. |
| Live move of the current item: `Move`, currency moves, only `CurrentPosition` raised | Same, over `ItemRemoved` + `ItemInserted` | Match | WinRT has no `Move`; the pair is folded back into one. |
| Current item dropped by live filtering: to the item that takes its place, or the last | Same | Match | Same rule as a removal. |
| Source `Replace` of the current item, same place: the replacement is current | Same on a shaped view | Match | Unshaped views keep `CollectionView`'s behavior (next row). |
| — (unshaped views: `VectorCollectionView` before a rule, `IsSourceGrouped` over a source that is not an `ICollectionViewFactory`, a factory view without `ICollectionViewShaping`, and app views) | `CollectionView`'s shipped contract (a `Replace` of the current item moves to the first) | Deviate (keep) | Shipped behavior; only views that shape get the WPF rules. |
| `Remove` of the current item; insert before it; a `Replace` that moves: item at its place or last; position shifts; item at its place | Same (unchanged `CollectionView` code) | Match | — |
| `MoveCurrentTo*` to the current item: no events | `CurrentChanging` + `CurrentChanged` | Deviate (keep) | Shipped `ICollectionView` contract, same class shaped or not; `Selector` sync relies on the events. |
| `MoveCurrentToPosition` out of range: throws `ArgumentOutOfRangeException` | Clamps to before first / after last | Deviate (keep) | Shipped contract. |
| A cancelled `MoveCurrentTo*`: returns `IsCurrentInView` | Returns false | Deviate (keep) | Shipped contract. |
| Empty view: before first and after last | Before first | Deviate (keep) | WinUI derives both flags from the position. |
| Currency members during `DeferRefresh`: throw | Work on the output as last recomputed | Deviate | WinUI `ICollectionView` never throws; a selection handler may move currency while the app defers. |
| First item added to an empty view: currency before it (`AdjustCurrencyForAdd`), whatever it was; `PropertyChanged` for the currency properties, no `CurrentChanged` | The same on a shaped view | Match | An unshaped view keeps `CollectionView`'s shipped behavior (an empty view after the last item stays after it). |
| **Views, lifetime and editing** | | | |
| `CollectionViewSource.GetDefaultView(object)` / `IsDefaultView(ICollectionView)` (`ViewManager` default view) | Not added; use `CollectionViewSource` | Skip | WinUI controls don't use default views, and WPF's lifetime isn't GC-safe with native sources (see "Default view lifetime"). They would need `ItemsControl` default-view support. |
| `ViewManager.GetViewRecord` caches a view per source | `CollectionViewManager::GetViewRecord` always creates a view | Deviate (keep) | Each CVS holds its `View` and `ItemsControl` never shows a default view, so a cache would have nothing to share; a CVS whose `Source` goes back to a previous collection gets a new view (currency on the first item), where WPF reuses the old one. A cache would also need a GC-safe lifetime (see "Default view lifetime"). |
| `CollectionViewSource : ISupportInitialize`: `BeginInit` / `EndInit` hold back `EnsureView` until markup has set every property | Not available | Deviate | WinUI's XAML parser has no `ISupportInitialize` pass. Rules declared after `Source` in markup are copied as they are parsed, each recomputing the view; bind `Source`, or declare it after the rules. |
| A CVS over an `IEnumerable` source gets one view (`EnumerableCollectionView`) that can shape from the start | Over an `IIterable` or `IVectorView` source, the first rule replaces `View` with a view that can shape | Deviate | Shipped contract: a CVS without rules keeps the shipped unshaped view over such a source. Code that cached `View` before adding the first rule reads `View` again. |
| `CollectionViewType`, `DataSourceProvider` and `IListSource` sources, protected `OnSourceChanged` | — | Skip | `ICollectionViewFactory` covers custom views; no consumer needs the rest. |
| The view's `Filter` is the CVS's `FilterStub` wrapper, which holds the CVS weakly and accepts every item once it is gone | The same: the wrapper holds the CVS weakly, raises its current handlers, and accepts every item once the CVS is gone | Match | No reference cycle between the view and the CVS (see "Lifetime" under "Architecture"). Keep the CVS alive while its `Filter` event should filter, as in WPF (a CVS in a page's resources lives with the page). Filtering on after the CVS is gone would need the view to hold the handlers, and through them the page, which is the leak `FilterStub` prevents; an app that keeps its CVS behaves the same either way. |
| `ICollectionView.Contains`, `IsEmpty`; `CollectionView.Count`, `GetItemAt`, `IndexOf` | `IVector.IndexOf` / `GetAt` / `Size` | Skip | WinRT's `ICollectionView` is an `IObservableVector`: `Contains` is `IndexOf`'s `found`, `IsEmpty` is `Size == 0`. |
| `CollectionView.Comparer`, `NeedsRefresh`, `IsInUse`, `DetachFromSourceCollection`, `IItemProperties` | — | Skip | Members of WPF's public view class; WinUI has no public view class, and none has a consumer. |
| `ListCollectionView` as a public, composable class (`RefreshOverride`, `PassesFilter`, `Compare` overrides) | `GroupDescription` subclasses, the `Filter` delegate or event, and `CustomSort` | Skip | See "Extensibility" and "Out of scope". |
| `ItemCollection` shaping (`ItemsControl.Items.SortDescriptions`) | — | Skip | A separate proposal (see "Out of scope"). |
| `IEditableCollectionView`, `IEditableCollectionViewAddNewItem`, `NewItemPlaceholder`, `IEditableObject` | — | Skip | Editing is not supported; a separate optional interface on the view (as WPF's is separate from `ICollectionView`) would add it without breaking changes (see "Out of scope"). |
| Internal class and method names (`ListCollectionView`, `LiveShapingList`, ...) | WPF's names where the structure matches; `ProcessGroupedCollectionChanged`, `Plan`/`ApplyGroupedInsertion`, `LiveShapingState` where it does not | Deviate (keep) | The code is shaped differently (plan before raising, for exception safety; no `LiveShapingList` swapped in); WPF's names would claim a parity the structure lacks. "Internal names follow WPF" maps them. |

**Porting from WPF.** Most code ports by name, but not all of it compiles unchanged: the two enums are renamed
(`CollectionViewSortDirection`, `CollectionViewStringComparison`); `Culture` is a BCP-47 string; a
`GroupDescription` subclass overrides `GroupNameFromItemCore` / `NamesMatchCore`; `CustomSort` takes a delegate
(`(a, b) => comparer.Compare(a, b)`); a group comparer casts to `ICollectionViewGroup2`; `ICollectionView.Groups` is
`CollectionGroups`, and `SortDescriptions` / `Filter` are on `ICollectionViewShaping`. Behavior differs only in
the rows marked Deviate; the ones a port meets most often: strings sort in the user's locale when `Culture` is
empty (WPF: invariant); `SortDescription` has no value equality; descriptors are UI-thread objects; groups ordered
by `ItemCount` stay in that order as items change; a CVS change that leaves the view's rules as they were, or a
same-value set on a `GroupDescription`, raises no `Reset` (call `Refresh()` to recompute); source changes made
inside `DeferRefresh` are applied in one recompute; and setting the CVS's `Culture` to empty clears only a culture
it copied. To filter, attach one `Filter` handler and call `View.Refresh()` when its inputs change: adding or removing a
handler re-applies all the CVS's rules, which replaces a sort set on the view (a TableView header sort). In C#, after
adding or removing a `Filter` handler while another one is attached, call `View.Refresh()`.
As in WPF, keep the `CollectionViewSource` alive while its `Filter` event should filter.

## Usage

```xml
<Page.Resources>
    <!-- WPF's markup: the rules on the CollectionViewSource, Source set by code (or a binding). -->
    <CollectionViewSource x:Name="PeopleSource" Filter="OnPeopleFilter" IsLiveSortingRequested="True">
        <CollectionViewSource.SortDescriptions>
            <SortDescription PropertyName="LastName" />
            <SortDescription PropertyName="FirstName" />
        </CollectionViewSource.SortDescriptions>
        <CollectionViewSource.GroupDescriptions>
            <PropertyGroupDescription PropertyName="Department" />
        </CollectionViewSource.GroupDescriptions>
    </CollectionViewSource>
</Page.Resources>

<ListView ItemsSource="{Binding Source={StaticResource PeopleSource}}">
    <ListView.GroupStyle>
        <GroupStyle>
            <GroupStyle.HeaderTemplate>
                <DataTemplate>
                    <!-- DataContext is the computed group; Key is the GroupDescriptions value. -->
                    <TextBlock Text="{Binding Key}" />
                </DataTemplate>
            </GroupStyle.HeaderTemplate>
        </GroupStyle>
    </ListView.GroupStyle>
</ListView>
```

```csharp
PeopleSource.Source = people;   // e.g. ObservableCollection<Person>

void OnPeopleFilter(object sender, FilterEventArgs e) => e.Accepted = ((Person)e.Item).IsActive;

// The same rules in code:
PeopleSource.SortDescriptions.Add(new SortDescription("LastName", CollectionViewSortDirection.Ascending));
PeopleSource.GroupDescriptions.Add(new PropertyGroupDescription("Department"));
((ICollectionViewShaping)PeopleSource.View).Filter = item => ((Person)item).IsActive;   // the view's predicate

people.Add(new Person { /* ... */ });   // View refreshes automatically
person.LastName = "Adams";              // moves the item: live sorting is on (LastName is a sort property)
```

To filter by an input that changes (a search box), keep one `Filter` handler attached that reads the input, and call
`PeopleSource.Refresh()` (or `Refresh()` on its view) when the input changes. Adding or removing a handler re-applies
all the CVS's rules, which replaces a sort set on the view, such as a TableView header sort.

A custom grouping derives from `GroupDescription`, as in WPF:

```csharp
sealed class InitialGroupDescription : GroupDescription
{
    protected override object GroupNameFromItemCore(object item, int level, string culture) => ((Person)item).LastName[..1];
    protected override bool NamesMatchCore(object groupName, object itemName) =>
        string.Equals((string)groupName, (string)itemName, StringComparison.CurrentCultureIgnoreCase);
}
```

Property names use the same path syntax and resolution as `{Binding Path=...}`, including nested paths
(`Address.City`). An empty name means the item itself, as in WPF.

## Behavior

- **Opt-in.** Shaping starts when `SortDescriptions` or `GroupDescriptions` is non-empty, the `Filter` event has a
  handler, or `CustomSort` is non-null.
  Touching the collections without adding anything does not rebuild `View`. Before that, `View` is the usual
  unshaped view, but a flat `View` over a vector source (`IVector` or `IBindableVector`, not `IsSourceGrouped`, not
  `ICollectionViewFactory`) already answers `ICollectionViewShaping`, so a consumer given only
  `new CollectionViewSource { Source = items }.View` (for example a control's `ItemsSource`) can start shaping it.
- **Precedence.** `IsSourceGrouped = true` keeps its shipped behavior: the CVS does not shape its view. A source that
  implements `ICollectionViewFactory` keeps its own view, whatever `IsSourceGrouped` (as in `GetViewRecord`), and the
  CVS shapes it as WPF's `ApplyPropertiesToView` does
  when that view implements `ICollectionViewShaping`: each rule is copied when the view's `CanSort` / `CanGroup` /
  `CanFilter` allows it (`CustomSort` needs `CanSort`), and live shaping where `CanChangeLive*` is true (see
  "Extensibility"). A rule the view cannot apply (a description, `CustomSort` or a `Filter` event handler on an
  `IsSourceGrouped` CVS over another source, over a factory whose view does not implement `ICollectionViewShaping`, or one its `Can*`
  rejects) throws `InvalidOperationException` (`E_ILLEGAL_METHOD_CALL`) instead of being ignored, when the rule is
  added or when the view is created with it, as WPF's `CannotSortView` / `CannotGroupView` / `CannotFilterView`. CVSs
  without rules are unaffected when `IsSourceGrouped` or over a factory whose view does not implement
  `ICollectionViewShaping`.
- **Pipeline.** Filter, then stable multi-key sort, then group, level by level. Without a group order
  (`GroupDescription.SortDescriptions` / `CustomSort`), groups appear in first-appearance order of the sorted
  items (WPF behavior).
- **Comparison.** Strings use `CompareStringEx` with the view's `Culture`, else the user locale. Numeric types compare as
  numbers exactly: two integers (including `Int64` and `UInt64`), and an integer against a `double` (no rounding above 2^53), with NaN before every other
  number (as `Double.CompareTo`); `DateTime`, `TimeSpan` and `Boolean` are also ordered. Keys of different kinds
  keep one total order, so a full sort and an incremental insert agree: `null`, then `Boolean`, numbers, `DateTime`,
  `TimeSpan`, strings, and last the values that cannot be ordered (custom objects, `Guid`, ...), which compare equal
  and so keep their source order. WPF's `Comparer.Default` throws `ArgumentException` on keys of different types
  instead (deviation: WinRT values have no `IComparable`, and a view that throws on a mixed column is not useful).
- **Output.** The view is read-only and never writes to the source. Both flat and grouped output are presented by
  the same view class (`VectorCollectionView`, WinUI's `ListCollectionView`); grouped output's `CollectionGroups`
  contain `ICollectionViewGroup` entries. `Group` is the computed group object (`Key`, `Name`), and `GroupItems` are
  the group's items.
- **Source changes.** `IObservableVector` sources and `IBindableVector` + `INotifyCollectionChanged` sources (for
  example `ObservableCollection<T>`) update the view automatically. On a **flat** shaped view (sort, filter and/or
  `CustomSort`, no groups) an `Add`, `Remove` or `Replace` is applied **incrementally**: the item is filtered, then
  placed by binary search on its sort keys (or `CustomSort`), ties broken by source index, which is exactly the
  position a full recompute gives it. The view raises the matching `ItemInserted`, `ItemRemoved` or `ItemChanged`
  (a replacement that moves is `ItemRemoved` + `ItemInserted`; one rejected by the filter raises nothing), so
  currency survives and consumers follow the change item by item instead of rebuilding. The view keeps one source index and the
  decoded sort keys per output item, so `Remove` is O(n) and `Add` is O(n) plus O(log n) key compares (no reads). On a **grouped** view the same changes are
  applied to the group tree (see the `ListCollectionView.AddItemToGroups` row of "WPF baseline and parity"): the
  item's bottom-level group raises the change at the item's position, every group above it raises it at the item's leaf index, a new or emptied group
  is inserted into or removed from its parent's `GroupItems` (`CollectionGroups` at the top level), and the view's
  items raise one change. A `Replace` that keeps the item's place is one `ItemChanged`, otherwise a remove and an
  insert. As in WPF, groups that exist do not move when their first item changes; `Refresh()` reorders them. A source
  `Reset`, a change under `DeferRefresh`, a change made while the view runs app code or raises its changes (see
  "Reentrancy"), or a size/index mismatch still triggers a **full recompute** and one `Reset`. `Refresh()` always recomputes fully. Plain `IVector` sources need
  `Refresh()`. `IIterable`-only sources are snapshotted, so re-set `Source`.
- **Descriptor changes.** A change to `SortDescriptions`, `GroupDescriptions` or `Filter` reshapes an already
  shaped `View` **in place** (one `Reset`), so a consumer holding `View` keeps a live view. When shaping first
  starts on a `View` that already answers `ICollectionViewShaping`, that same `View` is retargeted to the shaped
  output (one `Reset`; currency follows the item). Adding the first or removing the last `GroupDescription` also keeps
  the `View` (see "Grouping keeps the view"). A new `View` is created only when shaping first starts on a view that
  cannot shape (an `IIterable` or `IVectorView` source), or when `IsSourceGrouped` changes. Clearing every descriptor
  keeps the view, in source order. Wrap several changes in `DeferRefresh()` to recompute (and raise `Reset`) once; a
  new `View` asked for under a CVS deferral is published when it closes.
- **Grouping keeps the view** (WPF keeps its `ListCollectionView` and switches `Groups` between null and a group
  collection). On a shaping view, `CollectionGroups` is null while the view is flat and, while it groups, one
  `IObservableVector` object for the whole life of the view. Grouping starts or stops in place: the view switches
  its items and `CollectionGroups`, raises `PropertyChanged("CollectionGroups")`, then one `Reset` (a consumer that
  reacts to the property change reads the new items with the new groups). A regroup (a rule change, `Refresh()`, a
  source `Reset`) raises one `Reset` on `CollectionGroups` once every group is built, then one `Reset` on the view.
  When grouping stops, the group collection is emptied (one `Reset`) after the view's `Reset`, so it holds no items.
  Views that do not shape (`IsSourceGrouped` over a source that is not an `ICollectionViewFactory`, a factory view
  without `ICollectionViewShaping`, and app views) keep `CollectionView`'s behavior: an `IsSourceGrouped` change
  gives the CVS a new `View`, and their `CollectionGroups` changes are raised as `CollectionView` raises them.
- **Currency** (WPF `ListCollectionView`; `VectorCollectionView_Currency.cpp`). An unshaped view keeps
  `CollectionView`'s contract. On a shaped view:
  - A recompute (a rule change, `Refresh()`, a source `Reset`, grouping on or off, closing `DeferRefresh`) raises one
    non-cancelable `CurrentChanging` before it recomputes, places the currency before its `Reset` is raised (so a
    `VectorChanged` handler reads the new `CurrentItem` / `CurrentPosition`), then raises the changed currency
    properties and `CurrentChanged` once. Currency that was before the first item or after the last stays there; a
    current item is followed if it is still in the view, otherwise currency moves to the first item; an empty result is
    before the first. So a sort with nothing current (a synchronized `Selector` with nothing selected) selects nothing.
    A handler of the `Reset` that moves the currency (a synchronized `Selector` clears a selection the `Reset` moved) is
    overruled once, with a non-cancelable `CurrentChanging`, so the selection follows the item, as before.
  - A live move (`ItemRemoved` + `ItemInserted`) keeps currency on the moved item and raises only
    `PropertyChanged("CurrentPosition")`, as WPF's `Move`; an item live filtering drops moves currency to the item that
    takes its place, or the last, with one non-cancelable `CurrentChanging` / `CurrentChanged`, as a removal does.
  - A source `Replace` that keeps the current item's place makes the replacement current (WPF), instead of
    `CollectionView`'s move to the first item. A `Remove` of the current item moves currency to the item that takes
    its place, or the last, in both (`CollectionView`'s rule).
  - The first item added to an empty view puts currency before it, wherever it was (an empty view can be after the
    last item), and raises `PropertyChanged` for the currency properties that changed (WPF `AdjustCurrencyForAdd`).
  - A rebuilt `View` starts at the first item (WPF `ViewRecord.InitializeView`).
- **Reentrancy.** App code runs inside the engine (filters, `Filter` event handlers, property getters, converters, `GroupDescription` overrides,
  comparers) and while it raises its changes (every `VectorChanged`, `PropertyChanged`, `CurrentChanging` and `CurrentChanged` handler). A rule change,
  `Refresh()` or source change made from there is not dropped: it is recorded and the view recomputes once that work
  unwinds, then raises its own `Reset` (WPF refreshes re-entrantly; neither throws). A handler that changes the view
  on every change of it would never finish; after 8 rounds the view stops with `E_ILLEGAL_METHOD_CALL` and a message
  (WPF overflows the stack), and recomputes on the next change or `Refresh()`. While the view raises its changes it is
  mid-change, so an index write through it (`RemoveAt`, `InsertAt`) fails from a `CurrentChanging` or `CurrentChanged`
  handler as from a `VectorChanged` one, even once its rules were all removed (see "Reorder" under "Known risks").
  A descriptor collection (`SortDescriptions`, `GroupDescriptions`, `GroupNames`) tells its owner (the view, the CVS or
  the `GroupDescription`) of a change before the app's `VectorChanged` handlers, so a handler sees the view already
  reshaped by it, as in WPF, whose view and CVS subscribe first; a handler that throws does not stop the owner.
- **Exceptions in app code.** All the app code a change needs (filter, `Filter` event, getters, converters,
  comparers, `GroupDescription` overrides) runs before the view raises anything for it, so a failure never leaves a
  removal without its insertion; a grouped change plans the insertion for the tree as the removal will leave it. A
  handler of a change the view (or a group's `ItemCount`) raises that throws does not stop the view either: the change
  is finished and the failure is returned afterwards.
  - Called by the app (`Refresh()`, a rule change, closing `DeferRefresh`, `IsLive*`): the exception propagates to
    the caller, as in WPF. A recompute that fails keeps the previous output, which recomputes on the next change.
  - A source change: the view is one of the source's listeners, so the failure is not returned to the source (that
    would stop its other listeners and throw from the app's `Add`): the change the app code failed on is applied by a
    recompute (one `Reset`); if that fails too, the view keeps its output and recomputes on the next change. The
    failure is reported to `Application.UnhandledException` with the app's error info (its message and stack),
    through XAML's own error reporting (unlike an exception leaving a `DispatcherQueue` callback, which is not raised
    there and ends the app); unhandled, it ends the app. WPF lets it propagate from
    `CollectionChanged`. Only a failure that carries error info (an exception app code threw) is reported; a bare
    `HRESULT` from a framework listener of the view is contained without a report (a `CollectionViewContainedFailure`
    TraceLogging event records it: a local diagnostic event at warning level, with no Microsoft telemetry keyword or
    privacy tag, so it is not uploaded and needs no data review). "Carries error info" is a heuristic: a framework listener that originates error
    info is reported too. The report runs inside the
    source's change notification, so an `UnhandledException` handler that changes the same source re-enters it (an
    `ObservableCollection` throws). `E_OUTOFMEMORY` and `RPC_E_WRONG_THREAD` are not contained: they stop the change.
  - A live restore (a dispatcher callback): the same; the items placed before the failure stay placed.
- **Incremental loading.** A shaped view forwards `HasMoreItems` and `LoadMoreItemsAsync` unchanged to the collection
  it shapes when that implements `ISupportIncrementalLoading`, as an unshaped view does; the loaded items arrive as
  source changes and are placed by the rules like any other. A consumer that loads automatically decides
  when to stop: under a filter that rejects every loaded item it loads until the source reports no more, as it would
  for an app collection it filters itself (see "Out of scope" for a consumer-side throttle). WPF has no `ISupportIncrementalLoading` to compare with.
  `LoadMoreItemsResult.Count` is the source's count, not the view's.
- **Group notifications.** A computed group raises `PropertyChanged("ItemCount")` when an item joins or leaves it, as
  WPF's `CollectionViewGroup` does, so `{Binding ItemCount}` in a group header stays current.
- **Live shaping** (WPF `ICollectionViewLiveShaping`, `ListCollectionView.RestoreLiveShaping`). With `IsLiveSorting`,
  `IsLiveFiltering` or `IsLiveGrouping` on, the view observes each source item's live properties (see the
  `Live*Properties` row of "WPF baseline and parity" for which). A change marks the item, and at the next
  dispatcher turn the view restores every marked item, as WPF does with `Dispatcher.BeginInvoke(DataBind)` (WPF's runs ahead of input; see the live restore row):
  - **Sorting:** the item is placed by binary search among the items that are not marked (WPF's `FindPosition` skips
    `IsSortDirty` items). An item still in order raises nothing; one that moved raises `ItemRemoved` then
    `ItemInserted` (WinRT vectors have no `Move`; WPF raises `Move`). On a grouped view it moves within its group.
  - **Filtering:** an item the filter rejects after the change is removed; one it accepts is inserted at its sorted position.
    Without live filtering an item stays even if it no longer passes, as in WPF.
  - **Grouping:** an item whose group names changed leaves its group (an emptied group is removed) and joins the new
    one (a new group is inserted as a source add inserts it). Without live grouping it stays in its group but still
    moves within it when sorting is live.
  - Under `DeferRefresh` the marks wait; closing the last deferral restores them at once, incrementally, unless a
    rule change is pending, whose recompute observes the items afresh. A source change the view cannot follow
    incrementally makes the next restore a full recompute.
  - The observation follows the source: an added item is observed, a removed or replaced one is not, a recompute
    rebuilds it, and turning the features off or the view's destruction ends it. A property change raised from inside
    a restore (by its CustomSort, Filter or a handler of a change it raises) marks the item but, as WPF's
    `IsLiveShapingDirty` stays set until `RestoreLiveShaping` ends, queues no restore: the next live change restores
    it. Otherwise a comparer that writes the keys it sorts would restore the view at every turn while the view lives.
  - A source change made while a live sort edit waits for its restore is applied incrementally: the binary search
    skips the edited items, whose places are stale (WPF's `FindPosition`), and the restore then places them.
  - A move is a fine-grained change consumers can follow item by item, where a `Reset` makes them rebuild, so the
    restore prefers moves to a `Reset` by cost: a move costs two vector shifts (about 14 ns an item each at 100k
    items, measured before P-2 on fre; the cost model keeps that value until P-2 is measured, see "Optimizations
    without benchmark numbers") and two raised changes (about 30 µs each); a flat re-sort with a `Reset` about
    1.4 µs an item, a grouped recompute about 13 µs an item. While the k changed items' moves cost less than twice a
    `Reset`, or fit a budget of 50 ms, each is moved. Otherwise a flat view re-sorts once on its cached keys (reading
    only the changed items) and raises the fewest moves that reach the new order (the items outside the longest run
    still in order; none when the order did not change), or one `Reset` if those still cost more; a grouped view
    recomputes. At 100k items that is about 100 moves before a `Reset`, at 10k about 150, at 2k about 430, so a view
    of that size moves items and resets only for a mass change. WPF re-sorts with a `Reset` once 80% of the items
    changed (`LiveSortingDensityThreshold`) and insertion-sorts below.
  - Turning a live feature on, or changing what it observes, catches up on the changes made while they were not
    observed (WPF `RebuildLocalArray`): the view recomputes and raises a `Reset` only if its order changed. Changing
    `IsLiveSorting`, `IsLiveFiltering` or `IsLiveGrouping` raises `PropertyChanged` for it. The items are observed
    before that recompute reads them, so a change its app code makes to an item it already read (a `Filter` that
    edits another row) marks that item, and a restore at the next dispatcher turn places it. A `Refresh()` checks the
    observed items against the source first, as one may have been replaced without a change notification.
  - As for `{Binding}`, a live property must change on the view's thread: a `PropertyChanged` raised on another
    thread fails (`RPC_E_WRONG_THREAD`, an exception at the app's raise) rather than being silently missed.
  - The listeners are walked by the view's reference tracker walk, so items whose objects point back at the owner
    of the CVS do not form an uncollectable cycle.

## Design decisions and precedents

1. **Extend CVS rather than add a type.** This is what the API review and #4307 ask for. `ICollectionView` is frozen at
   `WinUIContract 1` (`dxaml/xcp/dxaml/idl/winrt/core/microsoft.ui.xaml.coretypes2.idl`, `interface ICollectionView`),
   so the shaping API is on CVS (and on its view through the optional `ICollectionViewShaping`), the way WPF's CVS
   proxies its view. The shaping itself is done by the view (see "Architecture").
2. **Experimental members on an existing framework class.** This follows the `Window.Width`/`MinWidth` and
   `XamlIsland.ShouldConstrainPopupsToWorkArea` precedent:
   - The model uses `[Platform("Feature_ExperimentalApi", ...)]` on the class and `[VelocityFeature("Feature_ExperimentalApi")]`
     on members. See `dxaml/xcp/tools/XCPTypesAutoGen/XamlOM/Model/Microsoft.UI.Xaml.cs:3478-3481` (Window.Width) and
     `:6084-6088` (XamlIsland).
   - The IDL gets a `[feature] [interface_name("...Feature_ExperimentalApi")]` member block
     (`coretypes2.idl:883-894`, Window).
   - The generated class adds a `forwarder_holder` and a QI that checks `Feature_ExperimentalApi::IsEnabled()`
     (`dxaml/xcp/dxaml/lib/winrtgeneratedclasses/Window.g.h:22-84`, `Window.g.cpp:48-53`).
3. **WPF's split: the view has the `Filter` predicate, the CVS has the `Filter` event.**
   - `ICollectionViewShaping.Filter` is a `CollectionViewFilter` delegate (WPF's `ICollectionView.Filter`, the
     Toolkit's `AdvancedCollectionView.Filter`): one well-defined result, no reflection, AOT-safe.
   - `CollectionViewSource.Filter` is the event (`FilterEventHandler`, `FilterEventArgs`), as in WPF; markup can hook
     it. The CVS has no `Filter` delegate, so the event can take WPF's name (WinRT, and the C# projection, cannot have
     a property and an event of one name on a class).
   - Precedent for an experimental framework delegate with a return value: `DataTemplateElementFactory`
     (`Microsoft.UI.Xaml.cs:3788-3792`, `microsoft.ui.xaml.controls.controls.idl:452-455`), stored in a `TrackerPtr`
     (`DataTemplate_Partial.h:30`).
4. **Markup-settable members are `DependencyProperty`s; the rest stay `PropertyKind.PropertyOnly`.** The XAML parser
   sets only properties in the type tables. `SortDescriptions`, `GroupDescriptions` and `Live*Properties` are
   read-only, DXaml-only `DependencyProperty`s whose collection is created on first read (the default-value path
   `Hub.SectionHeaders` uses, `DependencyProperty.cpp`), so `<CollectionViewSource.SortDescriptions>` fills them as
   `<ItemsControl.GroupStyle>` fills `GroupStyle`; the string collections take `<x:String>` items through
   `IUntypedVector`. `IsLive*Requested` are ordinary `DependencyProperty`s with public identifiers, as in WPF.
   `CustomSort` and `Culture` stay `PropertyOnly` (a delegate is not set in markup; see "Naming" for `Culture`). The
   XBF type, property and event tables are appended to by `runcodegen` (no reordering). `CollectionViewSource_Filter`
   is event 340 and `GroupDescription_PropertyChanged` event 341, indexes no shipped event has, so nothing is tombstoned;
   `GroupDescription_GroupNames` is property 2490 (a compiled-XAML test page loads it from XBF). A `SortDescription`
   held by a collection is sealed in the property system too: a markup or binding change to it, or an invalid
   `Direction` or `StringComparison`, is undone. Only the effective value is restored, so the binding, style or
   ThemeResource stays attached (as when a binding's conversion fails); the rejection is logged as a binding failure
   (`DebugSettings.BindingFailed`). A TwoWay binding does not write the restored value back: its source keeps the
   rejected value, and the next valid value flows as usual.
5. **Descriptors are `DependencyObject`s, like `AutomationAnnotation` and `Setter`.** A default constructor plus a
   convenience constructor, settable properties, creatable from markup. They are UI-thread objects (the free-threaded
   immutable classes they replace could not be created in markup). `GroupDescription` copies `NavigationTransitionInfo`
   (an abstract `DependencyObject` with a protected constructor and protected overridables, called through the
   generated `...Protected` helpers). Whole-class feature gating copies the generated
   `InputValidationContext.g.h:14-41` / `.g.cpp:24-37` pattern. `[Optional]` string constructor parameters follow
   `PropertyChangedEventArgs` (`Microsoft.UI.Xaml.Data.cs:57`). The enums are in the type tables (markup parses
   `Direction="Descending"`), experimental.
6. **Reuse the existing view classes; no new internal view type.**
   - `VectorCollectionView`, the view a CVS already creates over a vector, carries the engine and plays WPF's
     `ListCollectionView` (see "Architecture" below).
   - A new `CollectionView` subclass would need a `KnownTypeIndex` and metadata-table changes: framework views are
     `DependencyObject`s activated by type index, so a C++-only subclass cannot be created.
7. **Property paths use the framework's `PropertyPathListener`**, the same way `GroupedDataCollectionView` resolves
   `ItemsPath` (`GroupedDataCollectionView_Partial.cpp:302-323`). Paths therefore resolve exactly like `{Binding}`.
8. **Rebuild on descriptor change** copies `OnIsSourceGroupedChanged` → `EnsureView`
   (`CollectionViewSource_Partial.cpp:73`, `:122`), but only to start shaping a view that cannot shape. Otherwise
   the shaped view is reshaped in place, including when grouping starts or stops.
9. **`ICollectionViewShaping` is an optional interface on the view**, not a change to the frozen `ICollectionView`.
   It follows the `ICollectionViewFactory` / `ISupportIncrementalLoading` pattern of QI-able capabilities.
   `VectorCollectionView` implements it directly, and `QueryInterfaceImpl` answers it only when a CVS created the
   view to shape (`EnableShaping`): every view a CVS creates over a vector source (shaped or not), and the view it
   creates over a snapshot of any other source once a rule is set. An `IsSourceGrouped` view, a factory view, or a
   view created any other way does not offer it. As in WPF, the view has descriptor collections of its own, and the
   CVS copies its rules into them (see "Architecture").

### Naming

- **Enums.** WPF's names would be `ListSortDirection` and `StringComparison`. Both collide with .NET types an app's
  C# files import anyway: `System.StringComparison` (every file has `using System;`) and
  `System.ComponentModel.ListSortDirection` (in the base library, not WPF-only; every view model with
  `INotifyPropertyChanged` has `using System.ComponentModel;`). A same-named WinUI enum makes the simple name
  ambiguous (CS0104) in exactly the files that shape data. So both take the `CollectionView` prefix the other new
  Data types already use (`CollectionViewFilter`, `CollectionViewComparer`): `CollectionViewSortDirection`,
  `CollectionViewStringComparison`. Values match WPF's. The type names WPF has only in WPF assemblies
  (`SortDescription`, `GroupDescription`, `PropertyGroupDescription`, `FilterEventArgs`) keep WPF's names: a WinUI
  app does not reference them.
- **`ICollectionViewShaping`, not `ICollectionView2`.** The `2` suffix in WinUI names the next version of the same
  contract, which every implementer is expected to take on (`IUIElement2`-style; for an app-implemented interface,
  the next version a caller may require). `ICollectionView` is implemented by apps and toolkits; shaping is an
  optional capability that a paged or virtualized view may not have, like `ISupportIncrementalLoading` and
  `ICollectionViewFactory`, which are named for what they add. A consumer asks for it with a QI and falls back
  (see "Consumers"). So the capability name stays; it needs an API-council naming sign-off.
  `ICollectionViewLiveShaping` keeps WPF's name.
- **`Culture`** stays a `String` (`CultureInfo` is not a WinRT type). On the CVS it is a `DependencyProperty`, as in
  WPF: the setter throws on an invalid tag, and markup or a binding that sets one has it undone and logged (a
  `DependencyProperty` set from markup or a binding cannot report the error at a setter).

### Extensibility: views other than the framework's

- **Implementing the interfaces.** `ICollectionViewShaping` and `ICollectionViewLiveShaping` are not `exclusiveto`;
  an app or toolkit view can implement them next to `ICollectionView`, which `ICollectionViewShaping` requires.
  Consumers use only the interfaces: a control can sort any `ItemsSource` that answers `ICollectionViewShaping` by
  writing its `SortDescriptions` (or `CustomSort`) under one `DeferRefresh`, and `ItemsControl` regroups when such a
  view raises `PropertyChanged("CollectionGroups")` (see "Consumers").
- **A CVS drives a factory's view through its interfaces.** A source that implements `ICollectionViewFactory` can
  return a view that implements `ICollectionViewShaping` (and optionally `ICollectionViewLiveShaping`). The CVS then
  treats it as its shaping view, as it does its own `VectorCollectionView`, but reaches it only through those
  interfaces (`ApplyPropertiesToView`): under the view's `DeferRefresh`, it copies `Culture`, sort and `CustomSort`
  (if `CanSort`), groups (if `CanGroup`), the `Filter` event (if `CanFilter`), and each live feature whose
  `CanChangeLive*` is true; a rule the view cannot apply throws ("Precedence"). Any later change copies every rule
  again, waits for the CVS's `DeferRefresh`, and a copy that fails stays pending until the next copy or `cvs.Refresh()`,
  as for the framework's view. A factory's shaping view starts from the CVS's rules, even when the CVS has none: its
  own descriptions and live settings are replaced, as in WPF. If that first copy fails, the view is not published,
  `View` keeps its previous value (as in WPF) and the CVS does not shape it; each rule change then asks the factory
  for a view again, and that view's `Can*` decide, so removing the last rule it cannot apply publishes it.
  - **The `Filter` event** is set as the view's `Filter`: a delegate that refers to the CVS weakly and raises its
    current handlers on each call (WPF's `FilterWrapper`), and accepts every item once the CVS is gone. The view
    therefore does not keep the CVS alive. With no handlers, the CVS sets the view's `Filter` to null, as it does for
    its own view.
  - **A replaced factory view** (a new `Source`, or `IsSourceGrouped` set) keeps the rules copied into it, as in WPF,
    including that `Filter` delegate, which keeps raising the CVS's current handlers while the CVS lives (WPF's
    `FilterWrapper`). Later copies reach only the new view.
  - Descriptions copied into an app view's collections are the CVS's instances: a `SortDescription` is sealed by the
    CVS's collection that holds it, and the view follows a `GroupDescription` change through its `PropertyChanged`.
- **The contract a third-party view follows**: changes as `IObservableVector` changes (a move is a remove and an
  insert, a recompute a `Reset`); `CollectionGroups` null while flat, and `PropertyChanged("CollectionGroups")` then a
  `Reset` when grouping starts or stops; nested groups as `ICollectionViewGroup`s whose `GroupItems` are subgroups
  above the bottom level; `DeferRefresh` deferrals that tolerate `Close` from an error path.
- **Custom grouping** derives from `GroupDescription`; **custom filtering and sorting** use the `Filter` delegate or
  event and `CustomSort`. These cover WPF's `ListCollectionView` overrides of `PassesFilter` and `Compare`.
- **Not in scope:** a public, composable `ListCollectionView`-like class (overriding `RefreshOverride`,
  `ProcessCollectionChanged`) needs a new framework view type, per-item ABI calls for every override, and a review of
  composability; it is not in this change. A view that implements the interface says which rules it applies with
  `CanSort` / `CanFilter` / `CanGroup`, and its groups can implement `ICollectionViewGroup2`.

### Default view lifetime

WPF keeps a default view, and the rules set on it, alive as long as its collection: the view is subscribed to the
collection's `CollectionChanged`, so the collection roots the view, and the view roots the collection; both are in
one managed heap, so the GC collects them together. The WinUI equivalent is not GC-safe:

- A native table that holds the view strongly roots it, and with it the source it holds and any app delegate in its
  rules (`Filter`, `CustomSort`, a `GroupDescription` subclass). A filter lambda that captures the page that owns
  the list then keeps the page alive forever.
- Making the source hold the view (a strong `VectorChanged` handler, as WPF's event does) relies on the C#
  projection reporting that reference to the GC through the reference tracker. Delegates the framework hands to a
  managed event are not tracker-walked, so the cycle source → handler → view → source is invisible to the GC and
  leaks; for a native source it is a plain reference-count cycle. The framework subscribes weakly for this reason.
- An ephemeron (a `ConditionalWeakTable`: the view lives as long as the source) needs the garbage collector, which
  native code does not have.

A weakly held default view, the only safe option, would lose its rules after a GC unless the app kept the view, and
`ItemsControl` never shows a list through a default view, so its rules would reach only the controls it is given to.
So there is no public default view: `CollectionViewSource.GetDefaultView` and `IsDefaultView` are not
added, and apps shape a list through a `CollectionViewSource`. They would need `ItemsControl`
default-view support.

### Architecture: the view owns the engine

As in WPF, the view does the shaping: `CollectionViewSource` copies its rules into the view, and changes made on the
view do not flow back.

| WPF | WinUI |
|---|---|
| `CollectionViewSource.EnsureView` → `ViewManager.GetViewRecord` creates a `ListCollectionView` for an `IList` | `CollectionViewSource::EnsureView` → `CollectionViewManager::GetViewRecord` creates a `VectorCollectionView` for an `IVector` / `IBindableVector` (and, once a rule is set, for a snapshot of any other enumerable) and reports it shapeable |
| `CollectionViewSource.ApplyPropertiesToView` copies `SortDescriptions`, `GroupDescriptions` and `Filter` onto the view, and `OnForwardedCollectionChanged` / `OnForwardedPropertyChanged` copy them again when they change | `CollectionViewSource::ApplyPropertiesToView` copies the CVS's `SortDescriptions`, `GroupDescriptions`, `CustomSort`, `Culture`, `Filter` event and live shaping into the view's own collections and properties, under one view `DeferRefresh`; any later CVS rule change copies them all again (`CopyRulesToView`) |
| `ListCollectionView` owns `InternalList`, sorting, filtering, grouping, `DeferRefresh` | `VectorCollectionView` owns the source subscription, the rules, `InternalList`, `RefreshOverride`, `ProcessCollectionChanged`, the `DeferRefresh` level and the groups |

- **The view owns its rules; the CVS copies its own into it (WPF copy-and-forward).** The view has descriptor
  collections of its own: `cvs.SortDescriptions` and `((ICollectionViewShaping)cvs.View).SortDescriptions` are
  different collections. When the CVS creates a view, and whenever one of its rules changes, it copies them into
  `View` (`Clear`, then the CVS's descriptions, in order). A sealed `SortDescription` cannot change, so the view's
  collection holds the same instances; a `GroupDescription` can be held by the CVS, its `View` and a view it
  replaced, and a change to it regroups every view that still holds it. Nothing set on the view reaches the CVS: a
  sort added on the view stays on that view until the CVS's next rule change, and the next view (a new `Source`)
  starts from the CVS's rules.
  `cvs.CustomSort` is the CVS's own value: it is copied to the view, and setting it to null clears only a comparer
  the CVS copied there, not one set on the view. `cvs.Refresh()` first makes a copy a failed one left pending, then forwards to the view, unless that copy wrote a rule into a factory's view (whose deferral closing
  recomputed it). `cvs.Culture` is the CVS's own
  `DependencyProperty`, applied to each view and to `View` when it changes (WPF). The CVS's `Filter` event reaches the
  view as its `Filter` delegate (WPF's `ICollectionView.Filter`): each copy sets it to a wrapper that raises the
  handlers, or to null without handlers (see "WPF baseline and parity").
  A view the CVS has replaced keeps its rules and keeps following its own source, as each WPF view keeps the rules
  copied into it.
- **Every rule is copied on any change (WPF).** As WPF's `OnForwardedPropertyChanged` calls `ApplyPropertiesToView`,
  any CVS rule change (sort, `CustomSort`, group, `Filter` handlers, `Culture`, live shaping) copies every rule, so a
  sort, group, `Filter` or `Culture` set on the view is replaced by the CVS's: a view whose sort was changed from the CVS's
  `Name` to `Age` sorts by `Name` again when a `Filter` handler is added to the CVS, or when a handler is removed, even
  one that is not there (a C# handler reaches the CVS only when it is the first added or the last removed). The comparison is with the view's current rules, not with what the CVS
  last copied. A rule the view already has
  (the same descriptions in the same order, the same comparer, `Culture`, `Filter` and live settings) is not
  written again, and a view that has them all is neither deferred nor recomputed, so a change that leaves the view's
  rules as they are raises no `Reset`.
- **Copies are batched and re-entrancy-safe.** A copy runs under one view `DeferRefresh`, opened before its first
  write, so the view recomputes once. While a CVS deferral is open a change is recorded and the rules are copied when
  the last one closes; a new view asked for meanwhile (a new `Source`, `IsSourceGrouped`, `ItemsPath`) is created at
  that close, with every rule, and published once (WPF `EnsureView`), and until then `View` is the previous view. A copy that fails is made again with the next change or `cvs.Refresh()`. A CVS change made
  by app code during a copy (a `VectorChanged` handler on the view's collections) is picked up by that copy if it has
  not read that rule yet, and otherwise recorded and copied in another pass after it; a handler that changes the CVS
  after every copy stops after 8 passes with `E_ILLEGAL_METHOD_CALL`, as the view's own pending recomputes do. The view
  then holds the last completed copy, and the next CVS change copies the rest.
- **Lifetime.** The CVS holds its view (`View`); the view holds the CVS only weakly, through its `Filter` wrapper
  (WPF's `FilterStub`), so the two never form a reference cycle the GC cannot see. A consumer that holds only
  `cvs.View` (for example a control's `ItemsSource`) keeps a working, shapeable view after the app drops the CVS,
  with its sort and groups; as in WPF its `Filter` wrapper then accepts every item it is given, so an app that
  filters through the `Filter` event keeps the CVS alive (in a page's resources, or in a field). The app objects the view keeps between
  changes (the `CustomSort` comparer, a group description's `Converter` and `CustomSort`, a `GroupDescription`
  subclass, `GroupNames`) are held through tracked references its reference tracker walk reports, so a delegate that
  captures its page does not root the page.
- **Release builds.** Shaping is an experimental API: in a build without `MUX_PRERELEASE`, `EnsureView` takes the
  pre-shaping path, so the view never answers `ICollectionViewShaping` and `ItemsControl` attaches nothing.
- **`DeferRefresh`.** The level lives on the view. A deferral taken on the CVS takes one on its view while any CVS
  deferral is open, so deferrals from either side batch together.
- **Flat and grouped in one class.** A shaping view presents flat output directly and grouped output through an
  internal `GroupedDataCollectionView` over its group list, whose `CollectionGroups` it exposes. Each of the two
  output lists and the grouped presentation is created once, so switching between flat and grouped output keeps the
  view and its `CollectionGroups` object; the switch is announced with `PropertyChanged("CollectionGroups")` and a
  `Reset` (see "Grouping keeps the view"). The grouped presentation rebuilds `CollectionGroups` as one `Reset`
  (`GroupedDataCollectionView::SetRaisesSingleGroupsReset`); an `IsSourceGrouped` view's presentation still clears
  and refills its groups one notification at a time, as before.

### Internal names follow WPF

The engine (`VectorCollectionView_Shaping.cpp` with `_SourceChanges.cpp`, `_LiveShaping.cpp` and the private header
`VectorCollectionView_ShapingInternal.h`) and the CVS proxy (`CollectionViewSource_Shaping.cpp`) use the names
of their WPF counterparts so the logic can be read side by side with dotnet/wpf. Public API names are unaffected.

| WinUI internal | WPF counterpart | Role |
|---|---|---|
| `VectorCollectionView` (with shaping enabled) | `ListCollectionView` | The view over a vector; owns the engine and answers `ICollectionViewShaping`. Keeps its WinUI name (see decision 6). |
| `InternalList` (`VectorCollectionView::m_tpInternalList`) | `ListCollectionView.InternalList` | The shaped list the view presents. |
| `VectorCollectionView::RefreshOverride` | `ListCollectionView.RefreshOverride` | Full recompute: filter, stable sort, group. |
| `VectorCollectionView::RefreshOrDefer` | `CollectionView.RefreshOrDefer` | Recompute immediately, or when the last `DeferRefresh` closes; keeps currency. |
| `VectorCollectionView::ProcessCollectionChanged` / `ProcessCollectionChangedWithAdjustedIndex` | `ListCollectionView.ProcessCollectionChanged` / `ProcessCollectionChangedWithAdjustedIndex` | A source change: applied incrementally on a flat view, else a full recompute. |
| `CollectionViewSource::ApplyPropertiesToView` | `CollectionViewSource.ApplyPropertiesToView` | Gives a new view the CVS's rules. |
| `CollectionViewManager::GetViewRecord` | `ViewManager.GetViewRecord` | Picks the view class for a source. Always creates a view: there is no view cache (see "WPF baseline and parity"). |
| `CollectionViewGroupInternal` | `MS.Internal.Data.CollectionViewGroupInternal` | A computed group: its subgroups (`Items`) or items, its leaves, `Key` / `Name` / `ItemCount` / `IsBottomLevel`; `LeafCountBefore` and `FindSubgroupPosition` play `LeafIndexFromItem` and `FindIndex`. |
| `CollectionViewGroupRoot` | `MS.Internal.Data.CollectionViewGroupRoot` | The top of the group tree: the group descriptions per level (`GetGroupNames` = `GroupNameFromItem`, `NamesMatch`, the group order), `AddLoading` (`AddToSubgroups` while loading), `FindLeaf`. |
| `PlanGroupedInsertion` / `ApplyGroupedInsertion` / `ApplyGroupedRemoval` | `CollectionViewGroupRoot.AddToSubgroups` / `RemoveFromSubgroups` | An item joins or leaves the group tree incrementally. |
| `VectorCollectionView::ProcessGroupedCollectionChanged` | `ListCollectionView.AddItemToGroups` / `RemoveItemFromGroups` | A source change on a grouped view. |
| `VectorCollectionView::PassesFilter` | `CollectionView.PassesFilter` | The view's `Filter` delegate (for a CVS with `Filter` handlers, its wrapper). |
| `SortFieldComparer` | `MS.Internal.Data.SortFieldComparer` | Multi-key (or `CustomSort`) comparison in the view's `Culture`, used by the full sort, the incremental placement and the group order. |
| `VectorCollectionView::LiveShapingState` | `MS.Internal.Data.LiveShapingList` | The live paths (`SetLiveShapingProperties`) and one `LiveShapingItem` per source item, in source order. The view keeps its `InternalList`; WPF swaps in a `LiveShapingList`. |
| `VectorCollectionView::LiveShapingItem` / `LivePropertyObserver` | `MS.Internal.Data.LiveShapingItem` | The dirty flags of one item and a property path listener per live property (WPF binds a DP per property). |
| `VectorCollectionView::OnLivePropertyChanged` / `RestoreLiveShaping` | `LiveShapingList.OnItemPropertyChanged` / `ListCollectionView.RestoreLiveShaping` | Marks the item, then restores the marked items at the next dispatcher turn. |
| `FindSortedRange` | `LiveShapingBlock.FindPosition` | Binary search that skips marked items and reports the range an item is in order in. |

`VectorCollectionView`, `GroupedDataCollectionView`, `CollectionView` and `CollectionViewManager` are pre-existing
WinUI classes and keep their names.

## Hierarchy (experimental)

The view builds trees; TableView has no hierarchy of its own. A `CollectionViewSource.HierarchyDescription`
(`PropertyHierarchyDescription { ItemKeyPath, ParentKeyPath }`) turns the flat source into a tree: an item whose
`ParentKeyPath` value equals another item's `ItemKeyPath` value is its child. The view answers the experimental
`ICollectionViewHierarchy` (`HierarchyDescription`, `CanBuildHierarchy`, `CollectionNodes`, `NodeFromItem`); a node is
an `ICollectionViewNode` (`Item`, `Key`, `Parent`, `Children`, `IsContext`, `HasChildren`).

```xml
<CollectionViewSource x:Name="Processes" IsLiveSortingRequested="True">
  <CollectionViewSource.HierarchyDescription>
    <PropertyHierarchyDescription ItemKeyPath="Pid" ParentKeyPath="ParentPid"/>
  </CollectionViewSource.HierarchyDescription>
</CollectionViewSource>
<tv:TableView ItemsSource="{x:Bind Processes.View}"/>   <!-- tree rows -->
<ListView ItemsSource="{x:Bind Processes.View}"/>       <!-- the same nodes, depth first -->
```

| Rule | Behavior |
|---|---|
| Keys | Read once per item with the view's property path reader. Typed: `Int32` 5 ≠ `Int64` 5, strings ordinal, `Guid` by value, other objects by identity. A null or empty parent key, or one no item has, makes a root. |
| Filter | A node is kept if it matches or a descendant matches; kept non-matching ancestors are `IsContext`. The key index covers the unfiltered source, so a filtered-out parent never orphans its children. |
| Sort | `SortDescriptions`/`CustomSort` order every sibling list, roots included; ties in source order. |
| Grouping | Not with a hierarchy. The second rule is refused before it is added (`InvalidOperationException`): a `GroupDescription` is not added, a `HierarchyDescription` on a grouping `CollectionViewSource` is undone, and a view whose `CollectionViewSource` declares both is never created half-attached. `CanGroup` is false while a hierarchy is set; `CanBuildHierarchy` is false while grouping. |
| The view's list | Every kept node, depth first (pre-order), context nodes included; read-only. |
| Source changes | Add, Remove and Replace update the tree in place: a node and its subtree move as one; a removed parent's children become roots and are adopted again when the key returns. A Replace with the same keys updates in place; a same-object Replace raises `ItemChanged` on the flat list (a refresh, as a flat view does). Changes are published per vector (node lists first, then the flat list; a node arrives with its subtree complete). Over 64 rows of one change, the flat list raises one `Reset`. A node whose parent changes (orphaned or adopted) raises `PropertyChanged("Parent")`. |
| Live shaping | A live sort moves the node (with its subtree) among its siblings; a live filter change brings context ancestors in or out. Key changes are seen on `Replace`/`Refresh()`, not live. |
| Bad data | Never throws: a later duplicate key is a root that cannot be a parent, and its node's `Key` is null (only the owner reports the key, so a control that keys rows by `Key` never takes the duplicate for the owner); the member of a cycle that comes first in the source becomes a root. Logged once per recompute (binding debug output and a `CollectionViewHierarchyDataError` trace). A change that touches a duplicate owner or a cycle recomputes. |
| Recompute | `Refresh()`, a rule or description change, or a source `Reset`: one `Reset` on the flat list and on `CollectionNodes`; node objects are new. The old nodes are inert: each is detached first (`HasChildren` false, `Parent` null, without `PropertyChanged`), then its `Children` list empties and raises a `Reset` (after the roots' `Reset`, so a consumer that rebuilt from the new roots has already let go of them). `CollectionNodes` is one object for the view's lifetime (null while flat), and `PropertyChanged("CollectionNodes")` precedes the `Reset` when the hierarchy is turned on or off. |

A `HierarchyDescription` can be shared, as a `GroupDescription` can: one instance on several `CollectionViewSource`s (in code or as a markup resource) builds each view's tree, and a key path change rebuilds every view built with it. A view that its `CollectionViewSource` replaced keeps the shared description (it is not copied).

Engine: one native node per source item (`VectorCollectionView_Hierarchy.cpp`, `_HierarchyInternal.h`): key and
parent-key maps, waiting orphans by parent key, sorted kept-children lists, kept-subtree counts for pre-order index
math, and filter counts for context. Public nodes and their `Children` lists are created on first read and held
weakly by the store: one nobody references is released, and the next read makes a new node object (the same `Children`
list while that is referenced). `HasChildren` (raising `PropertyChanged("HasChildren")` when it changes) tells a consumer
whether to draw a chevron without making the `Children` list (a consumer of an app's nodes that lack `INotifyPropertyChanged` watches `Children` instead, as TableView does); `Children.Size` and `IndexOf` read the store, and
`NodeFromItem` uses an identity index built on its first call, so none of them makes other node objects. One source change
publishes at most 64 rows of fine-grained flat-list changes; once its running total passes 64, the rest is one `Reset`
(so a consumer may see some inserts, then the `Reset`). For TableView, a node list also implements a private interface
(`ICollectionViewNodeRows`, declared once in the private COM IDL
`dxaml\xcp\dxaml\idl\com\microsoft.ui.xaml.collectionviewnoderows-private.idl`, which TableView includes): it reads a
range of the list's nodes as rows (item, the key as the framework formats it, `HasChildren`, `IsContext`) without
making node objects, formats any key the same way (`FormatKey`, so TableView has one key encoder per view), and reports
a node's `HasChildren` change to the handlers of the list the node is in.

TableView (`TableViewRowFlattener_Tree.cpp`) shows `CollectionNodes` and the children of each expanded node, follows
those lists' changes as row splices (a splice of more than 64 rows is published as one `Reset`), and keeps expansion
intent keyed by the node's `Key` (collapsed baseline; context rows start expanded). Over the framework view's lists it
reads rows in bulk: a leaf row holds no node object and follows nothing, and a row learns `HasChildren` from the list it
is in. Over an app's view a collapsed row follows its node's `HasChildren`, and subscriptions are kept across rebuilds
for rows whose node stays. New TableView API: `ExpandRow`/`CollapseRow` (expanding also expands the ancestors),
`ExpandAllRows`/`CollapseAllRows`, `TableViewRow.Level`/`IsExpandable`/`IsExpanded`, and the row peer's
`IExpandCollapseProvider`. Two tables over one view keep their own expansion.

Performance (fre, VM, 100k items as 10k roots × 9 children): TableView settled load 847 ms (main 903 ms), one
settled insert into the expanded tree 11 ms (main 965 ms), view-only build 889 ms. A WPR profile of the view build
puts the engine's own code at ~3% of samples; the per-item key reads (two `ICustomPropertyProvider` reads through the
property path reader, boxed keys, GC) dominate, so a faster load needs a cheaper shared key reader, not tree changes.
Expanding a node with n children (settled, through the row peer), 100k / 500k: 128 / 413 ms (main 226 / 1,071), its
collapse 46 / 129 ms (main 45 / 148), `ExpandAllRows` over n/10 roots 158 / 594 ms (main 177 / 728); before the bulk
rows and one-Reset splices these were 705 / 3,663, 197 / 968 and 341 / 1,629 ms.

Flat and grouped tables pay nothing for the tree: `VerifyFlatAndGroupedTablesNeverRestampTreeState` asserts they never
restamp tree state (a `TableViewTestHooks` counter), and `BenchFlatAndGroupedPrepare` (Ignore; 10k rows, settled load and
scroll step, flat and grouped) is the timing baseline.

## Performance

n = source items, m = items shown, f = sort fields, G = groups at a level, L = levels, g = items in one bottom
group, k = items a live tick changed.

Baseline: the engine without the key caching, hashed group lookups, slot storage and cost-based live restore
below. Current: this design.

| Path | Baseline | Current |
|---|---|---|
| Full recompute (sort) | O(n·f) reads + O(m log m) compares, each re-decoding both keys (2 QIs, 2 `HSTRING` copies, `CompareStringEx`) | O(n·f) reads, each decoded once into a typed key (`LCMAP_SORTKEY` bytes for a string, exact integer, double, ticks) + O(m log m) `memcmp` or integer compares |
| Full recompute (grouping) | O(m·L·G) `NamesMatch` + every ancestor inserts each leaf mid-vector | O(m·L) hashed group lookups (a key per `StringComparison`: ordinal, invariant uppercase or the culture's sort key; a scalar's value; an object's identity), leaves appended to bottom groups (each ancestor's `ItemCount` counted as they load, O(L) an item), then each ancestor collects its leaves once |
| New group with group `SortDescriptions` on `Key`/`Name` | O(G) compares, 2 property reads each | O(log G) compares on keys read when the group was created (other paths, such as `ItemCount`, are still read at each compare, as in WPF) |
| New group with a group `CustomSort` | O(G) comparer calls (WPF's linear `FindIndex`); O(G²) for the G groups a `Refresh` creates | unchanged, as in WPF: the comparer is app code, so groups are placed by a linear scan of the siblings |
| Flat `Add` / `Remove` / `Replace` | O(n) scans + O(log m) compares reading the other item's keys + the vector shifts | the same scans, O(log m) compares on cached keys, no comparer rebuilt per change, no scan for an `Add`; the presented list shifts 4-byte slot numbers, not tracker pointers (see below) |
| Grouped `Add` / `Remove` / `Replace` | O(n) leaf search + O(L·G) `NamesMatch` | O(1) bottom group by source index + O(g) in it, O(L) hashed lookups; O(n) source-index shift |
| Group lookup, custom `GroupDescription` | O(G) `NamesMatch` calls per item and level (the ABI hop each time) | the name hashed as the default `NamesMatch` compares it (ordinal) and one `NamesMatch` call to confirm; a miss (a new group, or an override that matches more names than the default) scans the subgroups with `NamesMatch`, as WPF always does: O(m + G²) calls for a load instead of O(m·G) |
| Live tick, k changed items | O(n + k·(m + log m compares)), two changes per move; one `Reset` past fixed thresholds (k ≥ 80% of n, or n ≥ 1024 and k ≥ n/8, flat k ≥ 256) | k moves while they cost less than twice a `Reset` or 50 ms; else a flat view re-sorts on cached keys (only the k items are read), finds the longest run still in order (O(m log m)) and raises a move for each other item, or one `Reset` if those cost more; a grouped view recomputes; a source change while an edit waits is applied incrementally |
| `Refresh` with live shaping on | n·p listeners torn down and recreated | kept when the live properties and the items are unchanged |
| Live shaping setup, p live properties | n·p property path listeners (a listener, its step, a property access and a `PropertyChanged` handler each) | n `PropertyChanged` handlers and n tracked references for the plain property names on `INotifyPropertyChanged` items; a listener per item and path only for a dotted or indexed path, a `DependencyObject`, a map or a collection view |

Measured with `CollectionViewPerfBenchmarks` (`Ignore=True`; see "Test" for where they live; run them with
`te.exe ... /select:"@Name='*CollectionViewPerfBenchmarks*'" /runIgnoredTests`): amd64**fre**, Hyper-V test VM, C# items with
`INotifyPropertyChanged`, string keys of 8 random mixed-case letters, milliseconds.

| Scenario | 10k baseline | 10k current | 100k baseline | 100k current |
|---|---:|---:|---:|---:|
| `Refresh`, sort by a string | 160 | 42.7 | 1,714 | 493 |
| `Refresh`, filter + string sort | 67.9 | 22.9 | 860 | 253 |
| Group into 1,000 groups (`Ordinal`) | 2,232 | 81.2 | 21,749 | 828 |
| Group into 1,000 groups (`CurrentCultureIgnoreCase`) | 2,637 | 84.9 | 35,423 | 757 |
| Group into 3 levels | 346 | 134 | 10,067 | 1,590 |
| Flat `Add`, each | 0.21 | 0.17 | 1.7 | 1.4 |
| Grouped `Replace` (100 groups), each | 0.13 | 0.06 | 0.18 | 0.07 |
| `Refresh` with live sorting on | 1,781 | 52.0 | 3,131 | 533 |
| Live tick, 1,000 edits, flat | 284 | 16.5 | 2,450 | 143 |
| Live tick, 0.9·n edits (≈59% of items), flat | 1,694 | 53.7 | 230,143 | 726 |
| Live tick, 1,000 edits, 100 groups | 49.7 | 33.8 | 104 | 63 (one run: 1,424) |
| Live tick, 0.9·n edits, 100 groups | 322 | 105 | 6,005 | 1,275 |

Each number is one run (the sorts are the median of three); the 100k live ticks vary with garbage collection of the
preceding scenarios' items (the grouped 1,000-edit tick took 63 ms in two runs and 1,424 ms in a third, on the same
code path). The chk build is not a reference: every tracker pointer registers in a DBG-only registry
(`ReferenceTrackerManager::m_allTrackerPtrs`). As a sorted vector that registry made each release O(all tracker
pointers), so 100k live listeners took 20 minutes and small live views in the chk teardown benchmark 1.3–1.9 s each;
it is a hash set (DBG only; see "Optimizations without benchmark numbers" below).

The custom `GroupDescription` lookup and the cost-based live restore (same harness; milliseconds; "moves" or "Reset"
is what the tick raised):

| Scenario | 10k baseline | 10k current | 100k baseline | 100k current |
|---|---:|---:|---:|---:|
| Group into 1,000 groups by a C# `GroupDescription` subclass (no `NamesMatch` override) | 5,527 | 746 | 62,945 | 1,869 |
| The same with a C# `NamesMatch` override | 1,018 | 190 | 11,526 | 936 |
| `Replace` under that subclass, each | 1.50 | 0.26 | 1.45 | 0.28 |
| Live tick, 50 items changed, flat | 18 (moves) | 17 (moves) | 129 (moves) | 140 (moves) |
| Live tick, 255 items changed, flat | 328 (moves) | 11 (`Reset`) | 668 (moves) | 153 (`Reset`) |
| Live tick, 1,000 items changed, flat | 18 (`Reset`) | 13 (`Reset`) | 156 (`Reset`) | 162 (`Reset`) |
| Live tick, 0.9·n edits, 100 groups | 111 (`Reset`) | 121 (`Reset`) | 1,351 (`Reset`) | 1,474 (`Reset`) |

The subclass without an override is slower than the one with: its `NamesMatch` crosses the ABI twice (into the app's
class and back to the base), and each new group still asks it of every existing group (O(G²) calls, about 0.5 million
for 1,000 groups). Other rows are unchanged within run-to-run noise (±15%).

What is still O(n) per change, and why:

- **The presented list's integer arrays shift.** The view's output (`InternalList`, and each group's
  leaves) keeps each item's `TrackerPtr` in a slot that does not move while the item stays, with the order as a
  vector of slot numbers (`StableTrackerPtrVector`, see P-2 below). An insert or a remove still moves the later
  entries of three integer arrays (the order, the source indices and the sort key slots) and scans the source
  indices: O(n) memory moves of 4-byte values (expected a few ns an item; not measured), not O(n) lock-taking
  `TrackerPtr` moves. A live move
  is therefore O(n) with a small constant, plus O(log m) compares. An order-statistic tree (WPF's
  `LiveShapingTree`) would make it O(log n), but at 100k items the integer moves (~0.1–0.2 ms) are already below the
  cost of raising the two changes and of the consumers' handling of them, so it is not done.
- **Source index shifts.** A source insert or remove renumbers the later source indices (a scan of n integers).
- Each item still costs one property read per sort field, group level and live property on a full recompute, and
  one observer per item (a listener per item and path for paths that are not a plain name; WPF binds each).

### Optimizations without benchmark numbers

The expected effect is stated; the benchmarks that measure it are `BenchIncrementalChanges`, `BenchLiveSortingTick`
(including `LiveFlat.Create` / `LiveGrouped100.Create`) and `BenchTeardown`, on fre and chk.

- **Live view creation (chk).** In DBG builds every `TrackerPtr` a `WeakReferenceSource` owns registers in
  `ReferenceTrackerManager::m_allTrackerPtrs` (for the "every tracker pointer is walked" validation). As a sorted
  `vector_set` shrunk to fit on every erase, each registration and unregistration moves or reallocates the whole
  registry, O(all tracker pointers alive); with p property path listeners per live item, each with several registered
  tracker pointers, a live view's creation pays that O(N) dozens of times per item. Measured that way on
  amd64**chk**, `BenchTeardown` took 1.3–1.9 s to create a grouped, live-sorted, live-grouped view over 60 items, and
  non-live views got slower the more were alive (19 ms each for 100 views, 87 ms for 1,600). The registry is a hash
  set (O(1); DBG only, no fre change), and a live item creates far fewer tracker pointers (next item).
  Expected: chk creation per view in the low milliseconds and flat in the number of views alive; fre unchanged
  by the registry.
- **P-4, one `PropertyChanged` handler per item.** A live property that is a plain name (no `.`, indexer or
  attached property) on an `INotifyPropertyChanged` item that is not a `DependencyObject`, a map or a collection view
  is followed by one handler per item for all such properties, matching the name ordinally and treating a null or
  empty name as every property, exactly as the listener's `INPCListenerBase` does. The item is held by one tracked
  reference the view walks, as the listener held it. Other paths and items keep a listener per path. Expected:
  setup allocates one handler instead of p listeners (each a listener, a step, a property access and a handler) per
  item; for the teardown benchmark's three live properties, about 3× fewer `PropertyChanged` subscriptions and
  ~10× fewer tracker pointers. WPF binds each `LiveShapingItem` to each live property; here the binding engine's
  per-path machinery is not needed for a plain name, so it is not used.
- **P-2, presented-list storage.** `TrackerCollection` takes its storage as a template parameter (default
  `TrackerPtrVector`, so every other collection is unchanged). The view's lists use `StableTrackerPtrVector`: the
  `TrackerPtr`s live in a `TrackerPtrVector` that only grows at its end (an item keeps its slot until it leaves; a
  freed slot is reused), and the list order is a `std::vector<UINT>` of slots. `GetAt` is one more index; the
  reference tracker walk walks the slots (a free slot is empty), under the same lock as before; the order is not
  read by the walk, so it changes without the lock. Chosen over a chunked or gap buffer of `TrackerPtr`s because
  those still move tracker pointers (a gap buffer moves O(distance) per edit, a chunked list O(chunk)), and over
  making `TrackerPtrVector` itself relocate cheaply because that changes a lifetime primitive every collection in
  the framework uses. Expected: a flat `Add`/`Remove`/`Replace` at 100k from ~1.4 ms to ~0.1–0.2 ms (what is left
  is the integer scans and moves above and raising the change); a live move likewise; a grouped change does not
  move its group's tracker pointers. The live restore's cost model keeps `c_nsPerShiftedItem` at the measured 14 ns:
  an estimated 2 ns would prefer moves over a `Reset` for about 7× more items, changing what consumers see (moves
  they follow item by item rather than a `Reset` they rebuild for) without a measurement. Recalibrating it
  (and the move-versus-`Reset` item counts in "Behavior", computed at 14 ns) from `CollectionViewPerfBenchmarks` on amd64fre is listed in "Remaining work before leaving
  experimental".
- **P-5.** The tracker shift it listed is gone (P-2). The flat `std::find`, the source-index renumbering and burst
  coalescing are not changed: they are integer scans, and coalescing changes the notifications (out of scope).

## Consumers

The view is consumed only through `ICollectionView`, `ICollectionViewGroup` and the optional `ICollectionViewShaping`,
`ICollectionViewLiveShaping` and `ICollectionViewGroup2`; nothing in the view or the CVS knows a consumer. This
section is what each control does with it.

### ItemsControl, ListView, GridView and SemanticZoom

- **ListView / GridView / ItemsControl.** They read `ICollectionView.CollectionGroups` when a `GroupStyle`
  is set (`ItemsControl_Partial.cpp:2658`, `ItemContainerGenerator_Partial.cpp:1978`,
  `ModernCollectionBasePanel_CacheManager_Partial.cpp:146`). The group header's DataContext is the computed group, so
  `{Binding Key}` works. When `ItemsSource` is a shaping view (`ICollectionViewShaping`), `ItemsControl` also listens
  to its `PropertyChanged("CollectionGroups")` and clears its containers as for a new `ItemsSource`
  (`ItemsControl::OnCollectionViewPropertyChanged`); the next measure re-registers the items host, which subscribes
  to the new `CollectionGroups` and re-evaluates `IsGrouping` and the group header layout, and the view's `Reset`
  that follows regenerates the items with or without groups (WPF: `ItemsControl.IsGrouping` follows the view's
  groups). Other `ICollectionView`s are not listened to, so their behavior is unchanged.
- **SemanticZoom.** The zoomed-out view reads the same `CollectionGroups`
  (`ListViewBase_Partial_SemanticZoomInformation.cpp:386`); a binding to `View.CollectionGroups` follows the
  property change.
- **Nested groups.** ListView and GridView show the first group level, each group with all its leaves.
- **Incremental loading.** `ListViewBase` loads automatically through the view's forwarded `HasMoreItems` and
  `LoadMoreItemsAsync`; under a filter that rejects every loaded item it keeps loading until the source reports no
  more (see "Incremental loading").
- **Reorder** is off while `ItemsSource` is a sorted or filtered view (see "Reorder" under "Known risks").

TableView: see its [dev spec](TabularControls/TableView-dev-spec.md#collectionviewsource-views).

## Out of scope

- Key-selector delegates. The `CustomSort` comparer covers C++ and AOT callers.
- `GroupNames` in markup is supported; nested groups in ListView / GridView (they show the first level) are not.
- **Hierarchy V2**: grouping of roots, a children-path description, live reparenting, delegate key selectors (see
  "Hierarchy").
- **`ItemCollection` shaping** (`ItemsControl.Items.SortDescriptions` and friends, as WPF's `ItemCollection`): a separate
  proposal.
- **Editing** (`IEditableCollectionView`, `NewItemPlaceholder`): not supported; it would be a separate optional
  interface on the view.
- A public composable `ListCollectionView` (see "Extensibility").
- `Move` as a single change (a live move is a remove and an insert), and coalescing a burst of source changes (live
  property changes are coalesced per dispatcher turn, as in WPF).
- WPF's insertion-sort path for a restore where most items are marked: the cost-based restore replaces it (see
  "Live shaping").
- The remaining O(n) costs listed in "Performance".
- **An auto-load throttle.** Limiting automatic incremental loading when a filter rejects every item is a consumer
  concern (`ListViewBase`/TableView) and is not part of the view. Over an endless incremental source such a filter
  makes `ListViewBase` keep loading, since no item becomes visible and the view forwards the source's `HasMoreItems`.

## Known risks

- **Private framework/TableView ABI.** `ICollectionViewNodeRows` and `ICollectionViewNodeRowsHandler`
  (`microsoft.ui.xaml.collectionviewnoderows-private.idl`) are not for third parties and are not in the SDK. Change the
  IIDs on any change to them or to `CollectionViewNodeRow`. TableView keeps its per-node path for a list that does not
  answer them (an app's view) or that does not take its handler, so the interface can be withdrawn without breaking it.
- **Stable XBF indexes.** The hierarchy types and properties take stable XBF indexes 989/990 and
  2492–2494, appended after the shaping API's. They are append-only and persist in app `.xbf`: if another change
  takes those values first, they must be appended again after the new last index (regenerate, then
  check that no existing index moved), never renumbered.
- **`HierarchyDescription` factory.** MIDL emits an empty composable factory (`IHierarchyDescriptionFactory`) for any
  unsealed runtime class, with or without `constructor_name` (as for `SetterBase`, `Transition`, `UIElement`). A
  protected constructor added later goes into a new, versioned factory interface. Evidence: MIDL
  10.0.26100 on `unsealed runtimeclass Base { Int32 Value { get; }; }`, once with `[constructor_name("T.IBaseFactory")]`
  and once without, gives two winmds whose types (`IBase`, `IBaseFactory`, `Base`), interface lists, methods and
  attributes (`ComposableAttribute(T.IBaseFactory)`, the same factory GUID) are identical; the files differ only in
  the module MVID and the PE timestamp (17 bytes). Dropping `constructor_name` would change nothing.
- **Shaping QIs and the feature gate.** The view's `ICollectionViewHierarchy` QI, the hierarchy/grouping exclusivity
  checks and the TableView tree path require `Feature_ExperimentalApi`. The `ICollectionViewShaping` and live-shaping
  QIs belong to the shaping API and keep its gating (see "Dependency on the experimental CVS shaping API").
- **Telemetry registration.** The tree adds TableView feature bit `1 << 6` (`Hierarchy`; `1 << 4` stays retired),
  TiP reason 26 (`hierarchy_expansion_failed`) and measure 64745039 (`TableViewTreeExpansionTest`); the operation
  test's data version is 2 for the new reason. Before this ships: register the measure and reason with TiP, and make
  the usage dashboards decode bit `1 << 6` as the tree.
- **Codegen.** Generated outputs come from `dxaml\xcp\runcodegen.cmd`. See "Regeneration" below.
- **Flat/grouped switch.** Adding the first or removing the last `GroupDescription` keeps `View`; ListView, GridView
  and `ItemsControl` regenerate their containers as for a new `ItemsSource` (scroll position and realized containers
  are not kept, as after a `Reset`). A custom control that read `CollectionGroups` once per `ItemsSource` must listen
  to the view's `PropertyChanged("CollectionGroups")`. Changing `IsSourceGrouped` still gives the CVS a new `View`.
- **Reorder.** `ListViewBase` drag-reorder calls `RemoveAt` / `InsertAt` on the items source
  (`ListViewBase_Partial_Reorder.cpp:1498-1499`). Shaped views are read-only, so, as for grouped views, reorder is
  off while `ItemsSource` is a shaped view or an app `ICollectionViewShaping` view with a sort or a filter: keyboard
  reorder, drop, drag start, the live reorder animation and the item's reorder hints all ask
  `GetCanReorderItemsOverItemsSource`. WPF also blocks reorder on sorted views. The containers' visual states read a
  value cached per `ItemsSource` and items change (a rule change that moves no item leaves the hints stale until the
  next change; it is not cached while the view is mid-change or deferred) and ask only the internal view, so no app
  code runs from a visual state: over a sorted app view the hints show "reorderable" while the drag refuses. A drag
  over the list asks once, on `DragEnter`, app views included; keyboard reorder and drag start ask afresh. All of it
  is compiled only with `MUX_PRERELEASE`. A shaped view whose rules were all removed
  presents its source in order again; while it does (it listens to an observable source, its source indices are valid
  and no recompute is pending) its index writes go to the source, as WPF's view does once it does not need a local
  array, so reorder works again. A reorder picks the collection it writes to once (`GetReorderTarget`), so its
  `RemoveAt` and `InsertAt` reach the same collection even if a source handler adds a rule in between; the view then
  does not present source order, so the rest of a multi-item move stops and selection and focus follow the moved
  item to where the view shows it. If an `InsertAt` fails without inserting (the collection is one item short), the
  item is put back where it was; if it inserted and then failed (a change handler failed), it is left at its new
  place. Either way the error reaches the caller. This failure handling, like the rest of the reorder change, is
  `MUX_PRERELEASE` only: the stable build keeps `main`'s plain `RemoveAt` + `IFC(InsertAt)` move.
  The drop decides again whether the source is sorted or filtered, so a view an app sorts during the drag is
  not reordered. Over a source that raises no changes, a shaped view
  never writes through: writes fail and leave the source unchanged.
- **Full refresh cost.** `Refresh()`, a descriptor change and a source `Reset` recompute fully and raise `Reset`;
  consumers follow `Reset` semantics. Source `Add` / `Remove` / `Replace` are incremental on flat
  and grouped views.
- **Group objects.** A group is an internal `CollectionViewGroupInternal` that implements `ICollectionViewGroup`,
  `ICollectionViewGroup2` (`ItemCount`, `IsBottomLevel`) and `ICustomPropertyProvider` (so bindings see `Key`,
  `Name`, `Items`, `ItemCount` and `IsBottomLevel`). A group `CustomSort` gets these groups, as WPF's does; a top-level
  group is the object behind `CollectionGroups[i].Group`.
- **Items in several groups.** Once any item has a collection-valued group name, every later source change and live
  restore of that view is a full recompute (O(n log n) a change, one `Reset`) until a recompute builds a group tree
  without such items. The group tree marks such an item with its own marker, not the null that means "filtered
  out", so no reader of the per-item leaf table mistakes one for the other.
- **Inconsistent comparers.** An app `CustomSort` (on the view, or one a consumer installs for a column comparer)
  that is not an order, or whose items change while the view sorts, cannot corrupt the view: those sorts use a bounds-safe
  stable merge sort (`SafeStableSort`) that reads and writes only inside the range whatever the comparer returns.
  Such a comparer is not an error: the view keeps the permutation the sort produced, as WPF's `Array.Sort` keeps one
  (it throws `InvalidOperationException` only when introsort happens to run past the range, which depends on size and
  data). The common app comparer that never returns 0 (`a > b ? 1 : -1`, or `a <= b ? -1 : 1`) makes two equal items
  each "before" the other; that is a tie, and the items come out in order with ties in some order. Only a comparer that fails (throws) ends the sort; the view then keeps its previous output. A chk
  build running under a debugger checks neighbours after the sort and traces an order the comparer contradicts
  outright (the later neighbour is before the earlier one and not also after it) as the
  `CollectionViewContainedFailure` event with `E_INVALIDARG` and a debugger message; without a debugger, and in fre,
  no comparison is made after the merge. `SortDescriptions` compare cached keys with a total order
  (`CompareSortKeys`, then the unique source index), so they keep `std::stable_sort`; a group `CustomSort` places
  each new group by a bounded scan of its siblings. Cost: an already-sorted input takes about 2n comparisons (one per run
  join); otherwise the merge sort's n log n.
- **Deferral lifetime.** A `DeferRefresh` deferral that is never closed keeps the view stale (WPF behaves the same).
  It holds the view (or, for a deferral taken on the CVS, the CVS) strongly until closed.
- **View replaced under a deferral.** When the CVS's last deferral closes with a new `View` pending, the previous
  view's deferral closes first, so it applies the changes deferred on it (one recompute and `Reset` to its listeners)
  just before the new `View` is published.
- **API shape.** The `GroupDescription` base, the CVS `Filter` event and the enum names were settled in API
  review (see "Appendix: API review history" and "Naming"). `SortDescription` shares its simple name with WPF and the
  Toolkit's `AdvancedCollectionView` (`Microsoft.Toolkit.Uwp.UI.SortDescription`), so an app that uses both
  namespaces needs an alias. API review still has to approve `ICollectionViewShaping` as a capability name.
- **Descriptors are UI-thread objects.** `SortDescription` and `GroupDescription` are `DependencyObject`s (WPF's
  `SortDescription` is a free-threaded immutable struct), so they are created and changed on the UI
  thread (a view model built on a worker thread cannot create them), each has a core peer, and two
  `SortDescription`s with the same values are not equal. Their properties take `{Binding}`s in markup and
  `GroupNames` / `SortDescriptions` are read-only `DependencyProperty` collections markup fills, which need a
  `DependencyObject`; a free-threaded immutable `SortDescription` could be neither bound nor filled that way.
- **Errors in app code are reported, not thrown, for source changes and live restores** (see "Exceptions in app
  code"). An app that relies on `Add` throwing when its filter throws (WPF) sees no exception there; the error goes
  to `Application.UnhandledException` (and ends an app that does not handle it) and the view recomputes.
- **Feature gate in tests.** The new test assumes `Feature_ExperimentalApi` is enabled in the test configuration,
  like other experimental-API tests (for example `GridViewIntegrationTests.cpp:573`).
- **Live shaping cost and lifetime.** One `PropertyChanged` handler per `INotifyPropertyChanged` source item for its
  plain live property names, and one property path listener per item and other live path. A full
  recompute (a header sort, `Refresh()`) keeps them when the live properties and the source items are unchanged; a
  source `Reset` or a new live property list rebuilds them. The view walks them (and a group walks its key and
  its `PropertyChanged` handlers) in its reference tracker walk; they unsubscribe when an item leaves the source,
  when the features are turned off and when the view is destroyed. A restore after a turn in which most items
  changed costs one remove and one insert per moved item (one `Reset` when the moves would cost more, see "Live
  shaping").
- **Live moves and consumers.** A move is `ItemRemoved` + `ItemInserted`. ListView and GridView recycle the moved
  container, so selection and focus on it follow their remove semantics (focus stays in the list, on the item that
  took the removed one's place); a consumer can instead keep them on the moved item (see "Consumers").
- **Presented-list storage re-entrancy.** `StableTrackerPtrVector` frees a removed item's slot and takes it out of the
  order before the item is released (and `SetAt` releases the replaced item last), so code the release runs, even one
  that clears the list, sees a consistent list; every slot is bounds-checked before use (`TrackerPtrVector` only
  asserts) and the iterator fails fast on a slot past the end. `Clear` takes its items out first and
  releases them after the list is empty, so a release that inserts into the list does not grow the storage being
  walked.
- **`ICollectionViewGroup2` exposure.** The view's computed groups (`CollectionViewGroupInternal`) and
  `CollectionViewGroup` answer `ICollectionViewGroup2` in `QueryInterface` and `GetIids` when `Feature_ExperimentalApi`
  is enabled, reading the feature once, at construction, so `GetIids` sizes and fills its array from one answer.
  This is not a run-time switch: in C++ `Feature_ExperimentalApi::IsEnabled()` is a compile-time
  `true` in every build (`FeatureFlags.h`); only the IDL `feature` hides the interface from the stable WinMD. So a
  stable `IsSourceGrouped` group also answers `ICollectionViewGroup2` and lists its IID, as the generated
  experimental interfaces of other classes do (`CollectionViewSource.g.h`). Gating it on `MUX_PRERELEASE` instead
  would make stable `GetIids` equal main's; it is left as generated classes do it.
- **Inconsistent-order diagnostics.** chk traces an order an inconsistent `CustomSort` contradicts only
  under a debugger, so a chk run calls the app's comparer exactly as fre does (no extra calls, no comparer failure a
  caller counts); a failure in that pass is ignored and its error info cleared.
- **Failed reorder, prerelease only.** When an `InsertAt` fails and the collection is one item short,
  the item is looked for at the insert index by pointer identity, so a boxed value item (a new box on each `GetAt`)
  whose `InsertAt` inserted and then failed while a handler removed another item is inserted again. A failed reorder
  re-selects the item, which raises one more `SelectionChanged` while the error still propagates. Both are on the
  failure path only.

## Regeneration

Generated outputs come from `dxaml\xcp\runcodegen.cmd`; rerun it after a model change and keep its output.

| File | Change | Regeneration |
|---|---|---|
| `dxaml/xcp/tools/XCPTypesAutoGen/XamlOM/Model/Microsoft.UI.Xaml.Data.cs` | Source of truth (hand-authored) | — |
| `dxaml/xcp/dxaml/idl/winrt/core/microsoft.ui.xaml.coretypes2.idl` | Enum, delegate, two classes, CVS experimental block | Yes. Also expect `IReference<CollectionViewSortDirection>` in the enum `declare` block if the generator emits it. |
| `dxaml/xcp/dxaml/lib/winrtgeneratedclasses/CollectionViewSource.g.h/.g.cpp` | Forwarder, QI, accessors, `Refresh` | Yes |
| `dxaml/xcp/dxaml/lib/winrtgeneratedclasses/SortDescription.g.h/.g.cpp` (new) | Full class + factory | Yes |
| `dxaml/xcp/dxaml/lib/winrtgeneratedclasses/PropertyGroupDescription.g.h/.g.cpp` (new) | Full class + factory | Yes |
| `dxaml/xcp/dxaml/lib/winrtgeneratedclasses/FilterEventArgs.g.h/.g.cpp` (new) | Event args class | Yes |
| `Indexes.g.h`, `StableXbfIndexes.g.h`, `StableXbfIndexMapping.g.cpp`, `StableEventIndexes.g.csv`, `EnumDefs.g.h` | `CollectionViewSource_Filter` (340) and `GroupDescription_PropertyChanged` (341) event indexes, `GroupDescription_GroupNames` property index (2490), `CollectionViewSource_Culture` property index (2491), the enum | Yes (appended entries only) |
| `dxaml/xcp/dxaml/lib/Factories.g.cpp` | 2 forward declarations + 2 activation entries | Yes (ordering) |
| `dxaml/xcp/dxaml/lib/synonyms.g.h` | 5 typedefs (with `ICollectionViewShaping` and `ICollectionViewLiveShaping`) | Yes |
| `dxaml/xcp/dxaml/lib/winrtgeneratedclasses/Aggregate.g.cpp` | 2 includes | Yes |
| `dxaml/xcp/components/metadata/*`, `dxaml/xcp/core/metadata/*`, XBF indexes | None expected (PropertyOnly members, `IsCreateableFromXAML = false` classes, enum excluded from type tables) | Verify no diff |
| `dxaml/xcp/dxaml/idl/winrt/main/microsoft.ui.xaml.idl` | None | Add `declare` entries only if MIDL does not emit `IVector`/`IIterable` of the descriptor types |
| `packaging/Intellisense/*` | None | Regenerate docs XML when promoting |

Hand-written files: `CollectionViewSource_Partial.h/.cpp` (`EnsureView`), `CollectionViewSource_Shaping.cpp`
(the CVS proxy: rule properties, `ApplyPropertiesToView`, `DeferRefresh`, descriptor factories),
`VectorCollectionView_Partial.h` and the engine: `VectorCollectionView_ShapingInternal.h` (sort keys, the group tree,
failure containment, in the named namespace `DirectUI::ShapingEngine`), `VectorCollectionView_Shaping.cpp` (rules,
`ICollectionViewShaping`, recompute), `VectorCollectionView_SourceChanges.cpp` (incremental source changes) and
`VectorCollectionView_LiveShaping.cpp` (live shaping), `VectorCollectionView_Currency.cpp` (currency of a shaped view),
`PropertyGroupDescription_Partial.h` (group order), `CollectionViewLiveShapingProperties.h` (the `Live*Properties`
collections),
`CollectionViewManager.h/.cpp` (`GetViewRecord`), `CollectionViewRefreshDeferral.h`, and `wrtdxamlfoundation.vcxproj`.

## Test

`BindingIntegrationTests::CollectionViewSourceShaping`
(`dxaml/test/native/external/framework/dataBinding/tests`) covers:

- the unshaped view;
- `Filter` (the source is unchanged);
- descending sort by path;
- live refresh on source `Append` with current-item preservation;
- grouping (`CollectionGroups`, `Key`, `GroupItems`);
- returning to the unshaped view.

`BindingIntegrationTests::CollectionViewShapingInterface` covers `ICollectionViewShaping`: offered by a descriptor-less
flat view and not by an `IsSourceGrouped` view; starting shaping through it keeps the same view (one `Reset`, currency
kept); offered by flat and grouped shaped views; descriptor collections of the view's own, which a sort on the
view leaves the CVS's unchanged; sort, `Filter` and `Refresh()` through the view reshaping the same view in place; and
grouping through the view keeping that view.

Each further capability has a test in the same class:

- `CollectionViewSourceDeferRefresh`: descriptors set under a deferral take effect when it closes; nested
  deferrals (from the CVS and from the view) batch descriptor, `Filter`, `Refresh()` and source changes into one
  `Reset`; an idle deferral raises nothing.
- `CollectionViewSourceCustomSort`: `CustomSort` alone shapes the view with ties in source order; adding a
  `SortDescription` clears it; setting it on the view clears the view's `SortDescriptions` with one `Reset` and leaves
  the CVS's rules; a throwing comparer fails and leaves the items.
- `CollectionViewSourceCopiesRulesToView`: the view holds the CVS's descriptions in collections of its own; view edits
  stay on the view; a new `Source` gets the CVS's rules, not the old view's edits, and the old view keeps its own; a
  CVS sort change replaces the view's sort edits, and a CVS group change its group edits; a CVS group change also
  replaces a sort set on the view; a CVS change made by a handler during a copy is copied after it; `IsSourceGrouped`
  set after a view edit does not throw; one `GroupDescription` held by a retained old view and the new view regroups
  both; a view changed from the CVS's name sort to a value sort sorts by name again, with one `Reset`, when a
  `Filter` handler is added to the CVS.
- `CollectionViewSourceCustomSortHandover`: `cvs.CustomSort` is copied to the view; a comparer set on the view is the
  view's; clearing `cvs.CustomSort` clears only a comparer it copied; a CVS `SortDescription` drops the CVS's
  `CustomSort` and the view's; a CVS deferral inside a view deferral copies when it closes and recomputes once when
  the view's closes; a source change, `Refresh()` and sort, group and `Culture` changes under a CVS deferral
  recompute once; setting `cvs.CustomSort` to the value it has is not a change and leaves a sort set on the view; a view created under
  a CVS deferral gets the rules at once, keeps a sort written to it then, and recomputes once at the close.
- `CollectionViewSourceNewViewDuringCopy`: a view created while rules are copied into the old one (a `Filter`
  handler sets `Source`) is published with every rule, and the copy that was running leaves a consumer's sort on it.
- `CollectionViewSourceCopyPassLimit`: a view `SortDescriptions` handler that replaces the CVS's sort after every copy
  stops the copying after 8 passes with `E_ILLEGAL_METHOD_CALL`; the view holds and shows the last completed copy, one
  change behind the CVS, and the next CVS change copies the pending sort without an error.
- `CollectionViewSourceCopyFailsPartway`: a copy that fails partway propagates the failure, the CVS keeps its rules,
  and the kinds not copied are copied with the next change.
- `CollectionViewSourceRefreshCopiesPendingRules`: `cvs.Refresh()` copies the kinds a failed copy left pending.
- `CollectionViewSourceLiveWithRuleChangeRecomputesOnce`: a grouped view recomputes once, with one `Reset`, when the
  CVS changes a rule and turns live shaping on together, and when a new view gets rules and live shaping.
- `CollectionViewSourceSharedRulesDoNotLeakViews`: a view replaced by a new `Source`, and a released CVS with its view
  and `CustomSort`, are destroyed while a `GroupDescription` they shared lives on.
- `CollectionViewSourceGroupConverter`: `Converter` maps values to group keys and gets the level as its parameter and
  the view's `Culture` as its language; a default-constructed `PropertyGroupDescription` (`Ordinal`) regroups when
  its `PropertyName` or `Converter` is set.
- `CollectionViewSourceCustomGroupDescription`: a C++/CX `GroupDescription` subclass groups through its
  `GroupNameFromItem` and `NamesMatch` overrides (case-insensitive initials), incrementally too, and its
  `SortDescriptions` order its groups.
- `CollectionViewSourceGroupNames`: without a group order, `GroupNames` groups come first, in order, even when empty;
  an item joins its explicit group; an explicit group stays when it empties while another group goes; a new group
  goes after the explicit ones; a `GroupNames` change regroups.
- `CollectionViewSourceMarkup`: `XamlReader.Load` of a `CollectionViewSource` with `IsLiveSortingRequested`,
  `<SortDescription PropertyName Direction>`, `<PropertyGroupDescription PropertyName StringComparison>` and
  `<x:String>` live properties shapes the view once `Source` is set; a held `SortDescription` throws on change, a new
  one is settable; `ClearValue(IsLiveSortingRequestedProperty)` turns live sorting off.
- `CollectionViewSourceIncrementalUpdates`: `Add`, filtered `Insert`, `Remove` (currency kept), a moving `Replace`
  (`Remove` + `Insert`), an in-place `Replace` (`ItemChanged`) and a filter-accepted `Replace` (`Insert`) raise exactly
  those changes, the result matches `Refresh()`, a source `Reset` and a grouped view recompute fully.

WPF-parity additions, one test each in the same class:

- `CollectionViewSourceGroupedIncrementalUpdates`: on a sorted, grouped view an add joins its group, a new name
  inserts a group by its first item, removing a group's last item removes the group, a replace that changes group
  moves it, an in-place replace is one `ItemChanged`, each on the view, `CollectionGroups` and the group, with no
  `Reset`; the result matches `Refresh()`.
- `CollectionViewSourceMultiLevelGroups`: two descriptions nest groups (leaves in group order, `Items`, `ItemCount`,
  `IsBottomLevel`); adds and removes update the right level; the result matches `Refresh()`.
- `CollectionViewSourceGroupSort`: group `SortDescriptions` (`Name`, `Key`) and `CustomSort` order the groups, a new
  group is inserted in order, and they replace each other.
- `CollectionViewSourceGroupItemCountOrderIncremental`: under a group `ItemCount` order (ascending with ties, and
  descending then `Name`) an added item's new group is placed with its item counted, with no `Reset`, where a
  `Refresh()` places it.
- `CollectionViewSourceGroupCustomSortGetsGroups`: a group `CustomSort` gets the groups (`ICollectionViewGroup2`, whose
  `ItemCount` is the custom property's); a new group is compared with `ItemCount` 0 and the others with their counts,
  on a recompute and on an added item, at both levels of two descriptions (`IsBottomLevel` false above, true at the
  bottom); a group is placed once and later adds do not move it.
- `CollectionViewSourceGroupOrderSortsExplicitGroups`: a group order (`SortDescriptions` on `Name` or `ItemCount`, or
  a `CustomSort`) orders the `GroupNames` groups with the others, `GroupNames` order breaking ties, and places a new
  group among them.
- `CollectionViewSourceUpperGroupCountsWhileLoading`: a group `CustomSort` at the upper of two levels sees, while a
  recompute loads, the items each upper-level group holds so far.
- `CollectionViewSourceGroupItemCountOrderMovesGroup`: an add that leaves one group out of its `ItemCount` order
  moves that group (one removal and one insertion on `CollectionGroups`, its items on the view), with no `Reset`,
  keeps the current item, and matches `Refresh()`.
- `CollectionViewSourceFirstItemCurrency`: the first item added to an empty shaped view whose currency is after the
  last item puts the currency before it, raising the currency properties and not `CurrentChanged`.
- `CollectionViewSourceFirstItemCurrencyWithNestedInsert`: a `VectorChanged` handler that inserts a second item while
  the first item's insertion is raised still gets the currency properties raised, matching the final currency.
- `CollectionViewSourceDeferRefreshPublishesViewOnce`: `Source` set under a CVS deferral publishes no `View` until the
  deferral closes, then one view with the rules; the previous view is left untouched.
- `CollectionViewSourceCultureAndStringComparison`: `Culture` re-sorts (`sv-SE` vs `en-US`), an invalid tag throws;
  `Ordinal` vs `OrdinalIgnoreCase` group names.
- `CollectionViewShapingSourceCollection`, `CollectionViewSourceFilterEvent` (the `Filter` event alone, as the
  view's `Filter` wrapper; a `Filter` set on the view lasts until the CVS's next rule change; no handler, no `Filter`).

Live shaping, one test each in the same class. Each change is made, the dispatcher runs, and the view is
checked:

- `CollectionViewLiveSorting`: the `ICollectionViewLiveShaping` defaults, null rejected; no move without live sorting;
  `IsLiveSortingRequested` with empty `LiveSortingProperties` observes the sort property and an item that moved is
  one remove + insert while one still in order raises nothing; explicit `LiveSortingProperties` replace the default;
  three changes in one turn end in sorted order with no `Reset`; turning it off on the view stops it.
- `CollectionViewLiveFiltering`: no live filtering without `LiveFilteringProperties`; an item the filter rejects is
  removed and one it accepts is inserted at its sorted position; a change that keeps the result raises nothing.
- `CollectionViewLiveGrouping`: with the group descriptions' property observed an item moves to another group, an
  emptied group is removed, a new group is inserted; explicit `LiveGroupingProperties` replace the default.
- `CollectionViewLiveShapingObservedItems`: `PropertyChanged` handler counts per item: one per live property, none
  after remove, replace, source `Reset`, turning live shaping off or the CVS letting go of the view.
- `CollectionViewLiveShapingDeferRefresh`: live changes wait for the deferral, then are restored incrementally; with a
  rule change pending, closing recomputes once.

Grouping keeps the view:

- `BindingIntegrationTests::CollectionViewSourceGroupingKeepsView`: grouping on, a regroup by sort and by
  description (under `DeferRefresh`), grouping off and on again keep `View` and its `CollectionGroups` object; a
  switch raises `PropertyChanged("CollectionGroups")` before the view's `Reset`; a regroup raises one `Reset` on
  `CollectionGroups` (groups complete) and then one on the view; a source add stays incremental; ungrouping empties
  the group collection.
- `MoCoGroupingIntegrationTests::ListViewFollowsCollectionViewSourceGrouping` and
  `GridViewFollowsCollectionViewSourceGrouping` (`dxaml/test/native/external/controls/moco`): with the CVS `View` as
  `ItemsSource`, the control shows no headers, then three headers and `IsGrouping` after grouping on, follows a
  regroup, shows flat items after grouping off and groups again, all with the same `ItemsSource`.
Managed tests of the view live in the TableView API test project (`controls\dev\TableView\APITests`), which also
holds `CollectionViewPerfBenchmarks`
(`TableView_PerfBenchmarks_APITests.cs`, `Ignore=True`; see "Performance"):

- `TableView_ViewEngine_APITests` (`TableViewViewEngineTests`): random source operations, rule changes and refreshes
  (and, live, property edits) on flat, grouped and two-level views compared with a fresh view after each step;
  re-entrant changes from `VectorChanged` handlers and a `Filter`; incremental loading through a filtered view
  (`HasMoreItems` follows the source, including Reset-style loads and a cleared source, and a first match more than
  ten pages away is reached);
  a view held alone after a GC; no leak through live listeners; group `ItemCount`
  notifications; `GroupDescription.PropertyChanged` (`VerifyGroupDescriptionRaisesPropertyChanged`); currency before first / after last; exact `Int64` / `UInt64` keys; turning live sorting on;
  replaced views; rules on an `IsSourceGrouped` CVS; a factory's view (`VerifyFactoryViewReceivesRules`,
  `VerifySourceGroupedFactoryViewReceivesRules`, `VerifyFactoryViewStartsFromEmptyRules`,
  `VerifyFactoryViewCannotShapeThrows`, `VerifyFactoryViewWithoutShapingInterfaceThrows`,
  `VerifyFactoryViewForwardsLaterRuleChanges`, `VerifyFactoryViewEditsDoNotFlowBack`,
  `VerifyFactoryViewLiveShapingAppliedWhenSupported`, `VerifyReplacedFactoryViewKeepsForwardedFilter`,
  `VerifyFactoryViewFollowsGroupDescriptionChanges`,
  `VerifyFactoryViewFilterWrapperDoesNotLeakCvs`); off-thread live changes; a total order over mixed
  key types and NaN; a C# `GroupDescription` subclass (with and without `NamesMatch`) against a fresh view; no leak
  through a `CustomSort`, a group `CustomSort`, a `Converter` or a `GroupDescription` subclass that captures its
  owner; app code that throws (filter, `CustomSort`, converter, `GroupDescription` overrides, the `Filter` event, a
  view or group change handler) on insert, replace, remove and move leaves the source's other listeners informed and
  the view equal to a fresh view; a throwing comparer in a live restore and a throwing filter in `Refresh()`; a
  handler that refreshes on every change stops; a view's `Filter` stays with it; live ticks that move, raise
  nothing, raise only the few moves, or one `Reset`; and currency on a shaped view: one non-cancelable `CurrentChanging` before a recompute with the
  currency placed when its `Reset` is raised, then `CurrentChanged` once; a `Replace` of the current item in place on
  a shaped and an unshaped view; a live move that keeps currency on its item and a live filter that drops it. App code
  that re-enters or fails while the view or the CVS applies a change: a `CurrentChanged` handler that always refreshes
  (`VerifyCurrentChangedRefreshIsBounded`), descriptor handlers that see the reshaped view
  (`VerifyDescriptionHandlersSeeTheReshapedView`), a view handler that throws while grouping starts
  (`VerifyGroupingFinishesWhenViewHandlerThrows`), currency handlers that throw
  (`VerifyShapedCurrencyIsPlacedWhenHandlersThrow`), a factory's `CreateView` that sets `Source`
  (`VerifyFactoryCreateViewThatSetsSourceIsSuperseded`), live properties removed while copied
  (`VerifyLivePropertiesShrunkWhileCopiedAreCopied`), a `Filter` handler whose add throws
  (`VerifyFilterHandlerWhoseAddThrowsIsRemoved`), a `Culture` set while an invalid one is undone
  (`VerifyCultureSetWhileInvalidCultureIsUndoneIsApplied`), a factory's view whose `DeferRefresh` sets `Source` or closes the
  CVS's deferral (`VerifyFactoryViewDeferralFollowsTheCurrentView`), a `Refresh()` asked for while grouping starts and
  another handler throws (`VerifyRefreshRequestedWhileGroupingStartsRunsWhenHandlerThrows`) and a key changed during a mass live restore
  (`VerifyMassLiveRestoreKeepsChangesMadeWhileItRuns`).

## Remaining work before leaving experimental

- API review of the final shape, including `ICollectionViewShaping` as a capability name (see "Known risks").
- Recalibrating the live restore's `c_nsPerShiftedItem` and the move-versus-`Reset` item counts from
  `CollectionViewPerfBenchmarks` on amd64fre (see "Optimizations without benchmark numbers").
- Reference documentation (`packaging/Intellisense`) when the API is promoted (see "Regeneration").
- Controls that depend on the API leave experimental with it (see "Consumers").

## Appendix: API review history

Changes from the first API draft, made in API review. All of these change the experimental API only; the shipped
`CollectionViewSource`, `ICollectionView`, `ICollectionViewFactory` and `ICollectionViewGroup` are unchanged.

| Before | After | Why |
|---|---|---|
| `enum ListSortDirection` | `enum CollectionViewSortDirection` (same values) | Naming rule shared with `CollectionViewStringComparison` (see "Naming"). |
| `runtimeclass SortDescription` (immutable, `(String, ListSortDirection)` constructor only, not creatable from XAML) | `SortDescription : DependencyObject` with a default constructor, settable `PropertyName` / `Direction`, sealed once a `SortDescriptions` collection holds it | WPF's markup idiom. A change after sealing throws `InvalidOperationException`, as WPF's `SortDescription` does. |
| `PropertyGroupDescription` sealed, read-only, no base | `GroupDescription` (unsealed, protected constructor, `GroupNames`, `SortDescriptions`, `CustomSort`, overridable `GroupNameFromItem` / `NamesMatch`); `PropertyGroupDescription : GroupDescription` with a default constructor and settable `PropertyName`, `Converter`, `StringComparison` | WPF's base class, before leaving experimental (adding a base later is breaking). A property change regroups the views that use it, as WPF's `PropertyChanged` does. |
| `GroupDescriptions : IObservableVector<PropertyGroupDescription>` (CVS and `ICollectionViewShaping`) | `IObservableVector<GroupDescription>` | Follows the base class. |
| `CollectionViewSource.Filter` (delegate) + `event FilterRequested` | `event Filter` only; the delegate is the view's `ICollectionViewShaping.Filter` | WPF's names: the CVS has the event, the view has the predicate. The event name was taken only because the CVS also had the delegate. |
| `SortDescriptions`, `GroupDescriptions`, `Live*Properties` plain properties | read-only `DependencyProperty`s whose values are created on first use | `<CollectionViewSource.SortDescriptions>` etc. in markup. |
| `IsLive*Requested` plain properties | `DependencyProperty`s with `Is*RequestedProperty` statics | Settable in markup and bindable, as in WPF. |
| Group `Converter.Convert(value, Object, null, culture)` | `Convert(value, Object, level, culture)` | WPF passes the level as the converter parameter. |
