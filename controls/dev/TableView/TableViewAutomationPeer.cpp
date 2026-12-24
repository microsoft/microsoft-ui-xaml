// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "common.h"
#include "TableView.h"
#include "TableViewRow.h"
#include "TableViewGroupHeader.h"
#include "TableViewAutomationPeer.h"
#include "TableViewTestHooks.h"
#include "TVDiag.h"
#include "TableViewColumnHeaderAutomationPeer.h"
#include "TableViewCellAutomationPeer.h"
#include "TableViewRowAutomationPeer.h"
#include "TableViewAutomationHelpers.h"
#include "GroupedEntry.h"
#include "TableViewAutomationPeer.properties.cpp"

#include <algorithm>
#include <optional>
#include <unordered_map>

TableViewAutomationPeer::TableViewAutomationPeer(winrt::TableView const& owner)
    : ReferenceTracker(owner)
{
}

namespace
{
    using RowItemIndexLookup = std::unordered_map<winrt::hstring, std::vector<int32_t>>;

    // A column's DisplayMemberBinding text, read from the item without realizing the row. False
    // when the column has no binding a detached element can resolve.
    bool TryReadTextColumnValue(
        TableView& table,
        winrt::TableViewColumn const& column,
        winrt::IInspectable const& item,
        winrt::TextBlock& probe,
        winrt::hstring& text)
    {
        auto const binding = IsVisibleColumn(column) ? column.DisplayMemberBinding() : nullptr;
        // A detached probe cannot resolve element-relative sources.
        if (!binding || !binding.ElementName().empty() || binding.RelativeSource())
        {
            return false;
        }
        if (!probe)
        {
            probe = winrt::TextBlock{};
            // Converters format for the target's language, which a cell inherits.
            probe.Language(table.Language());
        }
        text = {};
        try
        {
            winrt::BindingOperations::SetBinding(probe, winrt::TextBlock::TextProperty(), binding);
            probe.DataContext(item);
            text = probe.Text();
            probe.ClearValue(winrt::TextBlock::TextProperty());
            probe.DataContext(nullptr);
        }
        catch (winrt::hresult_error const&)
        {
            // An app converter that throws only costs that column's text.
        }
        return true;
    }

    // Composes an unrealized row's name from its DisplayMemberBinding cells, read from the item
    // without realizing the row. Holds one bound probe per column so a scan over many rows
    // rebinds nothing; the destructor drops the bindings and the last item.
    class DisplayMemberNameComposer
    {
    public:
        explicit DisplayMemberNameComposer(TableView& table)
            : m_separator(LocalizedOrFallbackForTableViewAutomation(SR_TableViewCellTextSeparator, L", "))
        {
            for (auto const& column : table.Columns())
            {
                auto const binding = IsVisibleColumn(column) ? column.DisplayMemberBinding() : nullptr;
                // A detached probe cannot resolve element-relative sources.
                if (!binding || !binding.ElementName().empty() || binding.RelativeSource())
                {
                    continue;
                }
                winrt::TextBlock probe;
                // Converters format for the target's language, which a cell inherits.
                probe.Language(table.Language());
                try
                {
                    winrt::BindingOperations::SetBinding(probe, winrt::TextBlock::TextProperty(), binding);
                }
                catch (winrt::hresult_error const&)
                {
                    continue;
                }
                m_probes.push_back({ probe, binding });
            }
        }

        ~DisplayMemberNameComposer()
        {
            for (auto const& probe : m_probes)
            {
                Unbind(probe.element);
            }
        }

        DisplayMemberNameComposer(DisplayMemberNameComposer const&) = delete;
        DisplayMemberNameComposer& operator=(DisplayMemberNameComposer const&) = delete;

        winrt::hstring Compose(winrt::IInspectable const& item)
        {
            std::wstring composed;
            if (!item)
            {
                return {};
            }
            for (auto const& probe : m_probes)
            {
                winrt::hstring text;
                try
                {
                    probe.element.DataContext(item);
                    text = probe.element.Text();
                }
                catch (winrt::hresult_error const&)
                {
                    // An app converter that throws only costs that column's text; rebind so the
                    // failed evaluation's leftover Text cannot leak into a later row.
                    Unbind(probe.element);
                    try
                    {
                        winrt::BindingOperations::SetBinding(probe.element, winrt::TextBlock::TextProperty(), probe.binding);
                    }
                    catch (winrt::hresult_error const&)
                    {
                    }
                }
                if (text.empty())
                {
                    continue;
                }
                if (!composed.empty())
                {
                    composed += m_separator.c_str();
                }
                composed += text;
            }
            return winrt::hstring{ composed };
        }

    private:
        struct Probe
        {
            winrt::TextBlock element;
            winrt::Binding binding;
        };

        // Clears the binding before the DataContext so the binding is not re-evaluated against null.
        static void Unbind(winrt::TextBlock const& probe) noexcept
        {
            try
            {
                probe.ClearValue(winrt::TextBlock::TextProperty());
                probe.DataContext(nullptr);
            }
            catch (...)
            {
            }
        }

        winrt::hstring m_separator;
        std::vector<Probe> m_probes;
    };

    // A container-free data-item peer for an unrealized row: a selected row, or one handed out by
    // item enumeration. Reads never realize it; once realized it forwards to the row's peer but
    // keeps its own RuntimeId.
    class TableViewRowItemAutomationPeer :
        public TableViewBindingAutomationPeerT<
            TableViewRowItemAutomationPeer,
            winrt::ISelectionItemProvider,
            winrt::IVirtualizedItemProvider,
            winrt::IScrollItemProvider,
            winrt::IExpandCollapseProvider,
            ITableViewItemAutomationPeerAccess>
    {
    public:
        TableViewRowItemAutomationPeer(winrt::TableView const& table, winrt::IInspectable const& item, int32_t index, bool byIndex, bool enumerated = false)
            : m_table(winrt::make_weak(table))
            // Boxed values have no stable identity: a selected peer tracks its index while that row
            // stays selected, an enumerated one while the index stays in the source.
            , m_byIndex(byIndex)
            , m_enumerated(enumerated)
            , m_lastIndex(index)
        {
            m_item.Track(item);
        }

        // Weak references only: this peer is not a FrameworkElementAutomationPeer, so no core pointer outlives the row.
        TableViewRowItemAutomationPeer(winrt::TableView const& table, winrt::TableViewRow const& row)
            : m_table(winrt::make_weak(table))
            , m_row(winrt::make_weak(row))
            , m_bound(true)
        {
            auto const repeater = winrt::get_self<TableView>(table)->GetRowsRepeaterInternal();
            if (auto const view = repeater ? repeater.ItemsSourceView() : nullptr)
            {
                if (const int32_t index = repeater.GetElementIndex(row); index >= 0 && index < view.Count())
                {
                    CaptureBoundItem(view, index);
                }
            }
        }

        // Rebinding to the selected index picks the right occurrence of a duplicated item.
        bool TryRebind(winrt::IInspectable const& item, int32_t index)
        {
            if (m_byIndex ? m_lastIndex != index : !m_item.SameIdentityAs(item))
            {
                return false;
            }
            m_lastIndex = index;
            return true;
        }

        // Not forwarded like the other members: an unrealized row's set values are known without realizing it.
        int32_t GetLevelCore()
        {
            return ReadSetValue([](auto const& p) { return p.GetLevel(); },
                [this](TableView*, int32_t index) { return TableViewRowAutomationPeer::LevelAt(m_table.get(), index); });
        }

        int32_t GetPositionInSetCore()
        {
            return ReadSetValue([](auto const& p) { return p.GetPositionInSet(); },
                [this](TableView*, int32_t index) { return TableViewRowAutomationPeer::PositionInSetAt(m_table.get(), index); });
        }

        int32_t GetSizeOfSetCore()
        {
            return ReadSetValue([](auto const& p) { return p.GetSizeOfSet(); },
                [this](TableView*, int32_t index) { return TableViewRowAutomationPeer::SizeOfSetAt(m_table.get(), index); });
        }

        winrt::IInspectable GetPatternCore(winrt::PatternInterface const& patternInterface)
        {
            bool live = true;
            int32_t index = -1;
            winrt::AutomationPeer rowPeer{ nullptr };
            if (auto const bound = TryBoundRow(); bound.first)
            {
                rowPeer = bound.second;
            }
            else
            {
                index = UnboundIndex();
                live = index >= 0;
                rowPeer = RealizedRowPeer(index);
            }
            if (patternInterface == winrt::PatternInterface::ExpandCollapse)
            {
                // An unrealized tree row answers from the row metadata, so the pattern does not come and go as the row
                // scrolls in and out of view.
                TableViewRowInfo info{};
                if (rowPeer ? static_cast<bool>(rowPeer.GetPattern(patternInterface))
                        : live && TableViewRowAutomationPeer::TryGetTreeRowInfoAt(m_table.get(), index, info))
                {
                    return *this;
                }
                return nullptr;
            }
            if (patternInterface == winrt::PatternInterface::SelectionItem ||
                patternInterface == winrt::PatternInterface::VirtualizedItem)
            {
                const bool offered = patternInterface == winrt::PatternInterface::SelectionItem
                    ? live && winrt::get_self<TableView>(m_table.get())->CanSelectRows()
                    : live && !rowPeer;
                if (offered)
                {
                    return *this;
                }
                return nullptr;
            }
            // The row peer's ScrollItem is a framework default that GetPattern does not return.
            if (patternInterface == winrt::PatternInterface::ScrollItem)
            {
                if (rowPeer)
                {
                    return *this;
                }
                return nullptr;
            }
            return rowPeer ? rowPeer.GetPattern(patternInterface) : __super::GetPatternCore(patternInterface);
        }

        winrt::IInspectable NavigateCore(winrt::Microsoft::UI::Xaml::Automation::Peers::AutomationNavigationDirection const& direction)
        {
            using Direction = winrt::Microsoft::UI::Xaml::Automation::Peers::AutomationNavigationDirection;
            auto const bound = TryBoundRow();
            if (!bound.first)
            {
                UnboundIndex();
            }
            else if (direction != Direction::FirstChild && direction != Direction::LastChild)
            {
                return bound.second.Navigate(direction);
            }
            if (direction == winrt::Microsoft::UI::Xaml::Automation::Peers::AutomationNavigationDirection::Parent)
            {
                return RefreshParent();
            }
            return __super::NavigateCore(direction);
        }

        // Parented where realized rows are; re-resolved on use, as the template may have been reapplied.
        winrt::AutomationPeer RefreshParent()
        {
            auto const table = m_table.get();
            if (!table)
            {
                return nullptr;
            }
            winrt::AutomationPeer parent = winrt::FrameworkElementAutomationPeer::CreatePeerForElement(table);
            if (auto const repeater = winrt::get_self<TableView>(table)->GetRowsRepeaterInternal();
                repeater && winrt::VisualTreeHelper::GetChildrenCount(repeater) > 0)
            {
                if (auto const rowPeer = winrt::FrameworkElementAutomationPeer::CreatePeerForElement(
                        winrt::VisualTreeHelper::GetChild(repeater, 0).try_as<winrt::UIElement>()))
                {
                    if (auto const rowParent = rowPeer.Navigate(
                            winrt::Microsoft::UI::Xaml::Automation::Peers::AutomationNavigationDirection::Parent).try_as<winrt::AutomationPeer>())
                    {
                        parent = rowParent;
                    }
                }
            }
            SetParent(parent);
            return parent;
        }

        // Parented to the table so events raised before a client opens it still find a window.
        void ParentToTable()
        {
            if (auto const table = m_table.get())
            {
                SetParent(winrt::FrameworkElementAutomationPeer::CreatePeerForElement(table));
            }
        }

        hstring GetClassNameCore() { return winrt::hstring_name_of<winrt::TableViewRow>(); }

        winrt::AutomationControlType GetAutomationControlTypeCore()
        {
            if (auto const p = ContainerPeer())
            {
                return p.GetAutomationControlType();
            }
            return winrt::AutomationControlType::DataItem;
        }

        hstring GetLocalizedControlTypeCore()
        {
            if (auto const p = ContainerPeer())
            {
                return p.GetLocalizedControlType();
            }
            return __super::GetLocalizedControlTypeCore();
        }

        hstring GetNameCore()
        {
            if (auto const bound = TryBoundRow(); bound.first)
            {
                auto const name = bound.second.GetName();
                // The forward can run app code (a LabeledBy peer) that rebinds the row to another record.
                BoundRow();
                return name;
            }
            const int32_t index = RequireIndex();
            // A realized row composes its name from its cells, so it can differ from ItemToName.
            if (auto const rowPeer = RealizedRowPeer(index))
            {
                return rowPeer.GetName();
            }
            // Read from the source: m_item may be a weak reference to a box nothing else keeps alive.
            auto const tableImpl = winrt::get_self<TableView>(m_table.get());
            auto const item = tableImpl->UnwrapDataItem(tableImpl->GetRowsRepeaterInternal().ItemsSourceView().GetAt(index));
            if (auto const composed = DisplayMemberNameComposer{ *tableImpl }.Compose(item); !composed.empty())
            {
                return composed;
            }
            return ItemToName(item);
        }

        void ShowContextMenuCore()
        {
            if (auto const p = ContainerPeer())
            {
                p.ShowContextMenu();
            }
        }

        bool IsEnabledCore()
        {
            if (auto const p = ContainerPeer())
            {
                return p.IsEnabled();
            }
            auto const table = m_table.get();
            return !table || table.IsEnabled();
        }

        int32_t GetCultureCore()
        {
            winrt::AutomationPeer p = ContainerPeer();
            if (!p)
            {
                if (auto const table = m_table.get())
                {
                    p = winrt::FrameworkElementAutomationPeer::CreatePeerForElement(table);
                }
            }
            return p ? p.GetCulture() : __super::GetCultureCore();
        }

        // A bound peer owns the row's cells; a selected-item or detached peer does not, or it would steal them.
        winrt::IVector<winrt::AutomationPeer> GetChildrenCore()
        {
            auto const bound = TryBoundRow();
            if (bound.first)
            {
                return bound.second.GetChildren();
            }
            UnboundIndex();
            return nullptr;
        }

        void SetFocusCore()
        {
            if (auto const p = ContainerPeer())
            {
                p.SetFocus();
            }
        }

        bool IsSelected()
        {
            if (TryBoundRow().first)
            {
                return LiveRowPeer().IsSelected();
            }
            // Resolved first: it throws when the table is gone, before the table is dereferenced.
            const int32_t index = RequireIndex();
            return winrt::get_self<TableView>(m_table.get())->SelectedIndexInternal() == index;
        }

        winrt::IRawElementProviderSimple SelectionContainer()
        {
            RequireIndex();
            auto const peer = winrt::FrameworkElementAutomationPeer::CreatePeerForElement(m_table.get());
            return peer ? ProviderFromPeer(peer) : nullptr;
        }

        // The enabled check can run app code that rebinds the row, so the index is resolved after it.
        void AddToSelection()
        {
            ApplySelectionItemAction(TableViewRowAutomationPeer::SelectionItemAction::Add);
        }

        void RemoveFromSelection()
        {
            ApplySelectionItemAction(TableViewRowAutomationPeer::SelectionItemAction::Remove);
        }

        void Select()
        {
            ApplySelectionItemAction(TableViewRowAutomationPeer::SelectionItemAction::Select);
        }

        winrt::ExpandCollapseState ExpandCollapseState()
        {
            if (auto* const rowPeer = TryLiveRowPeer())
            {
                return rowPeer->ExpandCollapseState();
            }
            TableViewRowInfo info{};
            if (!TableViewRowAutomationPeer::TryGetTreeRowInfoAt(m_table.get(), RequireIndex(), info) || !info.IsExpandable)
            {
                return winrt::ExpandCollapseState::LeafNode;
            }
            return info.IsExpanded ? winrt::ExpandCollapseState::Expanded : winrt::ExpandCollapseState::Collapsed;
        }
        void Expand() { SetExpansion(true); }
        void Collapse() { SetExpansion(false); }

        void CaptureExpansionState(RowItemIndexLookup const& lookup)
        {
            if (!m_pendingExpansionState)
            {
                m_pendingExpansionState = ReadExpansionState(&lookup);
            }
        }

        void RaiseExpansionEvent(RowItemIndexLookup const& lookup)
        {
            const auto oldState = m_pendingExpansionState;
            if (!oldState)
            {
                return;
            }
            const auto newState = ReadExpansionState(&lookup);
            m_pendingExpansionState.reset();
            if (!newState || *oldState == *newState ||
                !TableViewTestHooks::AutomationListenerExists(winrt::AutomationEvents::PropertyChanged))
            {
                return;
            }
            // A realized row reports through its peer (whose EventsSource is this item peer).
            if (RealizedRowPeer(ItemIndex(&lookup)))
            {
                return;
            }
            RaisePropertyChangedEvent(
                winrt::ExpandCollapsePatternIdentifiers::ExpandCollapseStateProperty(),
                winrt::box_value(*oldState), winrt::box_value(*newState));
            TableViewTestHooks::NoteRowAutomationPropertyChanged(*this, L"ExpandCollapseState");
        }

        void Realize()
        {
            // An ElementPrepared handler can rebind this peer to another occurrence while the row is created.
            const int32_t index = RequireIndex();
            TableViewRowAutomationPeer::RealizeRowAt(m_table.get(), index,
                [this, index](winrt::TableViewRow const& row) { return IsItemRow(row) && ItemIndex() == index; });
        }

        void ScrollIntoView()
        {
            auto row = TryBoundRow().first;
            if (!row)
            {
                row = RealizedRow(RequireIndex());
            }
            if (!row)
            {
                ThrowElementNotAvailable();
            }
            winrt::BringIntoViewOptions options;
            options.AnimationDesired(false);
            row.StartBringIntoView(options);
        }

        winrt::UIElement TryBoundContainer() { return TryBoundRow().first; }

        int32_t SourceIndex() { return ItemIndex(); }

        int32_t RequireSourceIndex() { return RequireIndex(); }

        winrt::TableView Table() { return m_table.get(); }

        // The row realized for this item, or null while it is virtualized.
        winrt::TableViewRow TryRealizedRow()
        {
            auto const row = TryBoundRow().first;
            return row ? row : RealizedRow(ItemIndex());
        }

        int32_t __stdcall GetSourceIndex(::IUnknown* table) noexcept override
        {
            try
            {
                auto const owner = m_table.get();
                return owner && owner.as<::IUnknown>().get() == table ? ItemIndex() : -1;
            }
            catch (...)
            {
                return -1;
            }
        }

    private:
        void ApplySelectionItemAction(TableViewRowAutomationPeer::SelectionItemAction action)
        {
            // Enabled first: a realized row's app-derived peer can change the rows the index is resolved against.
            TableViewRowAutomationPeer::ThrowIfSelectionItemNotEnabled(IsEnabledCore());
            const int32_t index = RequireIndex();
            TableViewRowAutomationPeer::ApplySelectionItemActionAt(action, m_table.get(), index);
        }

        // -1 once the item left the source (or a boxed value's row was deselected); the table is alive when >= 0.
        int32_t ItemIndex(RowItemIndexLookup const* lookup = nullptr)
        {
            auto const table = m_table.get();
            auto const tableImpl = table ? winrt::get_self<TableView>(table) : nullptr;
            auto const repeater = tableImpl ? tableImpl->GetRowsRepeaterInternal() : nullptr;
            auto const view = repeater ? repeater.ItemsSourceView() : nullptr;
            if (!tableImpl || !view)
            {
                return -1;
            }

            if (m_bound)
            {
                if (auto const row = TryBoundRow().first)
                {
                    const int32_t index = repeater.GetElementIndex(row);
                    if (!m_item.IsTracking() && index < view.Count())
                    {
                        CaptureBoundItem(view, index);
                    }
                    m_lastSourceVersion = tableImpl->RowsSourceVersionInternal();
                    return m_lastIndex = index;
                }
                // Detached: the row recycled or rebound. The peer still names the item it was bound
                // to, resolved by identity. A boxed value has none, so it keeps its last index only
                // until the source changes; a peer never captured has nothing to resolve.
                if (m_byIndex)
                {
                    return m_lastIndex >= 0 && m_lastIndex < view.Count() &&
                        m_lastSourceVersion == tableImpl->RowsSourceVersionInternal() ? m_lastIndex : -1;
                }
                if (!m_item.IsTracking())
                {
                    return -1;
                }
            }

            const int32_t count = view.Count();
            const int32_t selectedIndex = tableImpl->SelectedIndexInternal();
            if (m_byIndex)
            {
                return m_lastIndex < count && (m_enumerated || m_lastIndex == selectedIndex) ? m_lastIndex : -1;
            }

            auto const matches = [&](int32_t index)
            {
                TableViewTestHooks::NoteRowItemExpansionLookup();
                return index >= 0 && index < count &&
                    m_item.SameIdentityAs(tableImpl->UnwrapDataItem(view.GetAt(index)));
            };
            // A selected peer tries the selected index first: after an insert, m_lastIndex can hold
            // another occurrence of the item. An enumerated or detached peer is that occurrence.
            for (const int32_t hint : { m_enumerated || m_bound ? m_lastIndex : selectedIndex, m_lastIndex })
            {
                if (matches(hint))
                {
                    return m_lastIndex = hint;
                }
            }
            if (lookup)
            {
                auto const item = m_item.Resolve();
                if (!item)
                {
                    return -1;
                }
                auto const found = lookup->find(TableViewRowFlattener::ObjectIdentity(item));
                if (found == lookup->end() || (m_bound && found->second.size() != 1))
                {
                    return -1;
                }
                return m_lastIndex = found->second.front();
            }
            int32_t found = -1;
            for (int32_t index = 0; index < count; ++index)
            {
                if (matches(index))
                {
                    if (!m_bound)
                    {
                        return m_lastIndex = index;
                    }
                    // A detached peer cannot tell which of several occurrences it was bound to.
                    if (found >= 0)
                    {
                        return -1;
                    }
                    found = index;
                }
            }
            return found >= 0 ? m_lastIndex = found : -1;
        }

        int32_t RequireIndex()
        {
            const int32_t index = ItemIndex();
            if (index < 0)
            {
                ThrowElementNotAvailable();
            }
            return index;
        }

        // A stale element throws, as every other member does; a realized row answers through its peer.
        template <typename FromPeer, typename FromIndex>
        int32_t ReadSetValue(FromPeer&& fromPeer, FromIndex&& fromIndex)
        {
            if (m_bound)
            {
                return fromPeer(BoundRow().second);
            }
            const int32_t index = RequireIndex();
            if (auto const rowPeer = RealizedRowPeer(index))
            {
                return fromPeer(rowPeer);
            }
            return fromIndex(winrt::get_self<TableView>(m_table.get()), index);
        }

        bool IsBound(winrt::TableViewRow const& row)
        {
            return IsEventsSourceOf(winrt::FrameworkElementAutomationPeer::FromElement(row));
        }

        // The realized row's peer, or null while the row is virtualized; throws for a stale element.
        TableViewRowAutomationPeer* TryLiveRowPeer()
        {
            auto rowPeer = TryBoundRow().second;
            if (!rowPeer)
            {
                rowPeer = RealizedRowPeer(RequireIndex());
            }
            auto const peer = rowPeer ? rowPeer.try_as<winrt::TableViewRowAutomationPeer>() : nullptr;
            return peer ? winrt::get_self<TableViewRowAutomationPeer>(peer) : nullptr;
        }

        // As the row peer's SetExpansion; an unrealized row is expanded by its identity, without realizing it.
        void SetExpansion(bool expand)
        {
            if (auto* const rowPeer = TryLiveRowPeer())
            {
                expand ? rowPeer->Expand() : rowPeer->Collapse();
                return;
            }
            auto const table = m_table.get();
            if (!table.IsEnabled())
            {
                throw winrt::hresult_error(UIA_E_ELEMENTNOTENABLED);
            }
            // The enabled check can run app code, so the index is resolved after it.
            const int32_t index = RequireIndex();
            TableViewRowInfo info{};
            if (!TableViewRowAutomationPeer::TryGetTreeRowInfoAt(table, index, info) || !info.IsExpandable)
            {
                throw winrt::hresult_error(UIA_E_INVALIDOPERATION);
            }
            winrt::get_self<TableView>(table)->SetRowExpansionAtInternal(index, expand);
        }

        std::optional<winrt::ExpandCollapseState> ReadExpansionState(RowItemIndexLookup const* lookup = nullptr)
        {
            const int32_t index = ItemIndex(lookup);
            TableViewRowInfo info{};
            if (index < 0 || !TableViewRowAutomationPeer::TryGetTreeRowInfoAt(m_table.get(), index, info))
            {
                return std::nullopt;
            }
            return !info.IsExpandable ? winrt::ExpandCollapseState::LeafNode :
                info.IsExpanded ? winrt::ExpandCollapseState::Expanded : winrt::ExpandCollapseState::Collapsed;
        }

        std::optional<winrt::ExpandCollapseState> m_pendingExpansionState;

        TableViewRowAutomationPeer& LiveRowPeer()
        {
            auto rowPeer = TryBoundRow().second;
            if (!rowPeer)
            {
                rowPeer = RealizedRowPeer(RequireIndex());
            }
            auto const peer = rowPeer ? rowPeer.try_as<winrt::TableViewRowAutomationPeer>() : nullptr;
            if (!peer)
            {
                ThrowElementNotAvailable();
            }
            return *winrt::get_self<TableViewRowAutomationPeer>(peer);
        }

        std::pair<winrt::TableViewRow, winrt::AutomationPeer> BoundRow()
        {
            auto bound = TryBoundRow();
            if (!bound.first)
            {
                ThrowElementNotAvailable();
            }
            return bound;
        }

        std::pair<winrt::TableViewRow, winrt::AutomationPeer> TryBoundRow()
        {
            auto const table = m_bound ? m_table.get() : nullptr;
            auto const repeater = table ? winrt::get_self<TableView>(table)->GetRowsRepeaterInternal() : nullptr;
            auto const row = repeater && repeater.ItemsSourceView() ? m_row.get() : nullptr;
            auto const peer = row ? winrt::FrameworkElementAutomationPeer::FromElement(row) : nullptr;
            if (!IsEventsSourceOf(peer) || repeater.GetElementIndex(row) < 0)
            {
                return { nullptr, nullptr };
            }
            return { row, peer };
        }

        // The index of an item without a bound row. A detached peer whose item cannot be resolved
        // is gone, like any element whose item left; a selected-item peer only reports -1.
        int32_t UnboundIndex()
        {
            return m_bound ? RequireIndex() : ItemIndex();
        }

        winrt::AutomationPeer ContainerPeer()
        {
            auto const bound = TryBoundRow();
            return bound.first ? bound.second : RealizedRowPeer(UnboundIndex());
        }

        bool IsItemRow(winrt::TableViewRow const& row)
        {
            if (m_bound && TryBoundRow().first)
            {
                return row == m_row.get() && IsBound(row);
            }
            // Identity-checked so a detached peer never forwards to a row now showing another item.
            return m_byIndex ||
                m_item.SameIdentityAs(winrt::get_self<TableView>(m_table.get())->UnwrapDataItem(row.DataContext()));
        }

        void CaptureBoundItem(winrt::ItemsSourceView const& view, int32_t index)
        {
            auto const tableImpl = winrt::get_self<TableView>(m_table.get());
            auto const item = tableImpl->UnwrapDataItem(view.GetAt(index));
            // Boxed values get a new box from each GetAt, so they have no identity to resolve by.
            m_byIndex = !item || !TableView::SameInspectableIdentity(item, tableImpl->UnwrapDataItem(view.GetAt(index)));
            m_item.Track(item);
            m_lastIndex = index;
            m_lastSourceVersion = tableImpl->RowsSourceVersionInternal();
        }

        winrt::TableViewRow RealizedRow(int32_t index)
        {
            if (index < 0)
            {
                return nullptr;
            }
            auto const row = winrt::get_self<TableView>(m_table.get())->GetRowsRepeaterInternal()
                .TryGetElement(index).try_as<winrt::TableViewRow>();
            return row && IsItemRow(row) ? row : nullptr;
        }

        winrt::AutomationPeer RealizedRowPeer(int32_t index)
        {
            auto const row = RealizedRow(index);
            return row ? winrt::FrameworkElementAutomationPeer::CreatePeerForElement(row) : nullptr;
        }

        winrt::weak_ref<winrt::TableView> m_table{ nullptr };
        winrt::weak_ref<winrt::TableViewRow> m_row{ nullptr };
        bool m_bound{ false };
        TableViewTrackedItemIdentity m_item;
        bool m_byIndex{ false };
        bool m_enumerated{ false };
        int32_t m_lastIndex{ -1 };
        uint64_t m_lastSourceVersion{ 0 };

    public:
        template <typename Forward, typename T>
        T ForwardToContainerPeer(Forward&& forward, T fallback)
        {
            auto const p = ContainerPeer();
            return p ? static_cast<T>(forward(p)) : fallback;
        }
    };

    // A container-free grid-item peer for a cell whose row was realized only to answer GetItem.
    // The row recycles once released, so this peer resolves the cell by item and column on each
    // use instead of owning a cell element.
    class TableViewCellItemAutomationPeer :
        public TableViewBindingAutomationPeerT<
            TableViewCellItemAutomationPeer,
            winrt::IGridItemProvider,
            winrt::ITableItemProvider,
            winrt::IVirtualizedItemProvider,
            winrt::IScrollItemProvider>
    {
    public:
        TableViewCellItemAutomationPeer(winrt::com_ptr<TableViewRowItemAutomationPeer> const& rowItem, winrt::TableViewColumn const& column)
            : m_rowItem(rowItem)
            , m_column(winrt::make_weak(column))
        {
        }

        bool Matches(int32_t index, winrt::TableViewColumn const& column)
        {
            return m_column.get() == column && m_rowItem->SourceIndex() == index;
        }

        int32_t SourceIndex() { return m_rowItem->SourceIndex(); }

        // A cell's parent is its row.
        void RefreshParent()
        {
            SetParent(m_rowItem.as<winrt::AutomationPeer>());
        }

        winrt::IInspectable GetPatternCore(winrt::PatternInterface const& patternInterface)
        {
            if (patternInterface == winrt::PatternInterface::GridItem ||
                patternInterface == winrt::PatternInterface::TableItem)
            {
                return *this;
            }
            auto const cellPeer = CellPeer();
            if (patternInterface == winrt::PatternInterface::VirtualizedItem)
            {
                if (!cellPeer && m_rowItem->SourceIndex() >= 0 && TryColumn())
                {
                    return *this;
                }
                return nullptr;
            }
            // The cell peer's ScrollItem is a framework default that GetPattern does not return.
            if (patternInterface == winrt::PatternInterface::ScrollItem)
            {
                if (cellPeer)
                {
                    return *this;
                }
                return nullptr;
            }
            return cellPeer ? cellPeer.GetPattern(patternInterface) : __super::GetPatternCore(patternInterface);
        }

        winrt::IInspectable NavigateCore(winrt::Microsoft::UI::Xaml::Automation::Peers::AutomationNavigationDirection const& direction)
        {
            if (direction == winrt::Microsoft::UI::Xaml::Automation::Peers::AutomationNavigationDirection::Parent)
            {
                RefreshParent();
                return m_rowItem.as<winrt::AutomationPeer>();
            }
            return __super::NavigateCore(direction);
        }

        hstring GetClassNameCore() { return L"TableViewCell"; }

        winrt::AutomationControlType GetAutomationControlTypeCore()
        {
            if (auto const p = CellPeer())
            {
                return p.GetAutomationControlType();
            }
            return winrt::AutomationControlType::DataItem;
        }

        hstring GetLocalizedControlTypeCore()
        {
            if (auto const p = CellPeer())
            {
                return p.GetLocalizedControlType();
            }
            if (auto const localized = TryGetLocalizedString(SR_TableViewCellLocalizedControlType); !localized.empty())
            {
                return localized;
            }
            return __super::GetLocalizedControlTypeCore();
        }

        hstring GetNameCore()
        {
            const int32_t index = m_rowItem->RequireSourceIndex();
            auto const column = RequireColumn();
            if (auto const p = CellPeer())
            {
                return p.GetName();
            }

            // Mirrors the realized cell's name, read from the item.
            auto const table = m_rowItem->Table();
            auto const tableImpl = winrt::get_self<TableView>(table);
            auto const item = tableImpl->UnwrapDataItem(tableImpl->GetRowsRepeaterInternal().ItemsSourceView().GetAt(index));
            winrt::TextBlock probe{ nullptr };
            winrt::hstring valueText;
            const bool isText = TryReadTextColumnValue(*tableImpl, column, item, probe, valueText);
            auto const headerText = ResolveColumnAccessibleName(table, column);
            if (valueText.empty())
            {
                // Other cell content cannot be read without a container; name it by its column.
                if (!isText)
                {
                    return headerText;
                }
                valueText = LocalizedOrFallbackForTableViewAutomation(SR_TableViewCellBlankName, L"blank");
            }
            // A reachable header item already gives the column context.
            if (tableImpl->AreColumnHeadersShownInternal() || headerText.empty())
            {
                return valueText;
            }
            return FormatLocalizedOrFallback(SR_TableViewCellNameFormat, L"%1!s!, %2!s!", headerText.c_str(), valueText.c_str(), L", ");
        }

        void ShowContextMenuCore()
        {
            if (auto const p = CellPeer())
            {
                p.ShowContextMenu();
            }
        }

        bool IsEnabledCore()
        {
            if (auto const p = CellPeer())
            {
                return p.IsEnabled();
            }
            auto const table = m_rowItem->Table();
            return !table || table.IsEnabled();
        }

        int32_t GetCultureCore()
        {
            return m_rowItem.as<winrt::AutomationPeer>().GetCulture();
        }

        // Children belong to the realized cell's own peer.
        winrt::IVector<winrt::AutomationPeer> GetChildrenCore() { return nullptr; }

        void SetFocusCore()
        {
            if (auto const p = CellPeer())
            {
                p.SetFocus();
            }
        }

        // IGridItemProvider
        int32_t Row()
        {
            const int32_t index = m_rowItem->RequireSourceIndex();
            RequireColumn();
            return index;
        }

        // Computed live, as a column can be hidden or moved while a client holds this provider.
        int32_t Column()
        {
            m_rowItem->RequireSourceIndex();
            auto const column = RequireColumn();
            const int32_t visibleIndex = VisibleColumnIndexOf(m_rowItem->Table().Columns(), column);
            if (visibleIndex < 0)
            {
                ThrowElementNotAvailable();
            }
            return visibleIndex;
        }

        int32_t RowSpan() { return 1; }
        int32_t ColumnSpan() { return 1; }

        winrt::IRawElementProviderSimple ContainingGrid()
        {
            auto const table = m_rowItem->Table();
            auto const peer = table ? winrt::FrameworkElementAutomationPeer::CreatePeerForElement(table) : nullptr;
            return peer ? ProviderFromPeer(peer) : nullptr;
        }

        // ITableItemProvider
        winrt::com_array<winrt::IRawElementProviderSimple> GetRowHeaderItems() { return {}; }

        winrt::com_array<winrt::IRawElementProviderSimple> GetColumnHeaderItems()
        {
            // Hidden headers are named into the cell instead, so reporting them would repeat the header.
            std::vector<winrt::IRawElementProviderSimple> headers;
            auto const table = m_rowItem->Table();
            auto const column = TryColumn();
            if (column && winrt::get_self<TableView>(table)->AreColumnHeadersShownInternal())
            {
                if (auto const headerPeer = GetRealizedColumnHeaderPeer(table, column))
                {
                    if (auto const provider = ProviderFromPeer(headerPeer))
                    {
                        headers.push_back(provider);
                    }
                }
            }
            return winrt::com_array(headers);
        }

        // IVirtualizedItemProvider
        void Realize()
        {
            RequireColumn();
            m_rowItem->Realize();
            if (auto const cell = RealizedCell())
            {
                cell.StartBringIntoView();
            }
        }

        // IScrollItemProvider
        void ScrollIntoView()
        {
            auto const cell = RealizedCell();
            if (!cell)
            {
                ThrowElementNotAvailable();
            }
            winrt::BringIntoViewOptions options;
            options.AnimationDesired(false);
            cell.StartBringIntoView(options);
        }

        winrt::UIElement TryBoundContainer() { return nullptr; }

        template <typename Forward, typename T>
        T ForwardToContainerPeer(Forward&& forward, T fallback)
        {
            auto const p = CellPeer();
            return p ? static_cast<T>(forward(p)) : fallback;
        }

    private:
        // The column while it is visible in the row's table.
        winrt::TableViewColumn TryColumn()
        {
            auto const table = m_rowItem->Table();
            auto const column = m_column.get();
            return table && IsVisibleColumn(column) &&
                winrt::get_self<TableViewColumn>(column)->GetOwningTableView() == table ? column : nullptr;
        }

        winrt::TableViewColumn RequireColumn()
        {
            auto const column = TryColumn();
            if (!column)
            {
                ThrowElementNotAvailable();
            }
            return column;
        }

        std::pair<winrt::TableViewRow, winrt::FrameworkElement> RealizedRowAndCell()
        {
            auto const column = TryColumn();
            auto const row = column ? m_rowItem->TryRealizedRow() : nullptr;
            if (!row)
            {
                return { nullptr, nullptr };
            }
            auto const rowImpl = winrt::get_self<TableViewRow>(row);
            auto const cellsHost = rowImpl->GetCellsHostPanelInternal();
            if (!cellsHost)
            {
                return { nullptr, nullptr };
            }
            for (auto const& child : cellsHost.Children())
            {
                if (rowImpl->GetCellOwningColumn(child) == column)
                {
                    return { row, child.try_as<winrt::FrameworkElement>() };
                }
            }
            return { nullptr, nullptr };
        }

        winrt::FrameworkElement RealizedCell() { return RealizedRowAndCell().second; }

        // The realized cell's peer, shared with tree navigation so both report one provider.
        winrt::AutomationPeer CellPeer()
        {
            auto const [row, cell] = RealizedRowAndCell();
            if (!cell)
            {
                return nullptr;
            }
            if (auto const rowPeer = winrt::FrameworkElementAutomationPeer::CreatePeerForElement(row)
                    .try_as<winrt::TableViewRowAutomationPeer>())
            {
                return winrt::get_self<TableViewRowAutomationPeer>(rowPeer)->GetOrCreateCellPeer(cell);
            }
            return winrt::FrameworkElementAutomationPeer::CreatePeerForElement(cell);
        }

        winrt::com_ptr<TableViewRowItemAutomationPeer> m_rowItem;
        winrt::weak_ref<winrt::TableViewColumn> m_column{ nullptr };
    };

    winrt::AutomationPeer ElementItemPeer(winrt::UIElement const& element)
    {
        auto const peer = element ? winrt::FrameworkElementAutomationPeer::CreatePeerForElement(element) : nullptr;
        auto const source = peer ? peer.EventsSource() : nullptr;
        return source ? source : peer;
    }
}
template<typename TChildren>
static int32_t VisibleColumnToChildIndex(TChildren const& children, int32_t visibleColumnIndex)
{
    int32_t currentVisibleIndex = 0;
    const auto count = children.Size();
    for (uint32_t i = 0; i < count; ++i)
    {
        auto const cellElement = children.GetAt(i).try_as<winrt::FrameworkElement>();
        winrt::TableViewColumn column{ nullptr };
        if (cellElement)
        {
            column = cellElement.Tag().try_as<winrt::TableViewColumn>();
        }
        if (!IsVisibleColumn(column))
        {
            continue;
        }

        if (currentVisibleIndex == visibleColumnIndex)
        {
            return static_cast<int32_t>(i);
        }
        ++currentVisibleIndex;
    }
    return -1;
}

// The body ScrollViewer's percent is computed against the repeater's estimated extent, which grows as
// rows near the end are realized, so a single SetScrollPercent(100) could land short. The peer itself is
// the Scroll provider, so every lookup returns the same object and every request goes through it.
winrt::IScrollProvider TableViewAutomationPeer::GetBodyScrollProvider()
{
    if (auto const impl = GetImpl())
    {
        if (auto const bodyScroller = impl->GetBodyScrollerInternal())
        {
            if (auto const svPeer = winrt::FrameworkElementAutomationPeer::CreatePeerForElement(bodyScroller))
            {
                return svPeer.GetPattern(winrt::PatternInterface::Scroll).try_as<winrt::IScrollProvider>();
            }
        }
    }
    return nullptr;
}

winrt::IScrollProvider TableViewAutomationPeer::BodyScrollProvider()
{
    if (auto const provider = GetBodyScrollProvider())
    {
        return provider;
    }
    throw winrt::hresult_error(UIA_E_ELEMENTNOTAVAILABLE);
}

bool TableViewAutomationPeer::HorizontallyScrollable() { return BodyScrollProvider().HorizontallyScrollable(); }
double TableViewAutomationPeer::HorizontalScrollPercent() { return BodyScrollProvider().HorizontalScrollPercent(); }
double TableViewAutomationPeer::HorizontalViewSize() { return BodyScrollProvider().HorizontalViewSize(); }
bool TableViewAutomationPeer::VerticallyScrollable() { return BodyScrollProvider().VerticallyScrollable(); }
double TableViewAutomationPeer::VerticalViewSize() { return BodyScrollProvider().VerticalViewSize(); }

void TableViewAutomationPeer::Scroll(winrt::ScrollAmount const& horizontalAmount, winrt::ScrollAmount const& verticalAmount)
{
    ++m_scrollRequest;
    BodyScrollProvider().Scroll(horizontalAmount, verticalAmount);
}

double TableViewAutomationPeer::VerticalScrollPercent()
{
    const double percent = BodyScrollProvider().VerticalScrollPercent();
    return percent != winrt::ScrollPatternIdentifiers::NoScroll() && IsLastRowAtBottom() ? 100.0 : percent;
}

void TableViewAutomationPeer::SetScrollPercent(double horizontalPercent, double verticalPercent)
{
    auto const inner = BodyScrollProvider();
    auto const impl = GetImpl();
    auto const scroller = impl ? impl->GetBodyScrollerInternal() : nullptr;
    // A request made during one of the layout passes below (by any caller) supersedes this one.
    auto const request = ++m_scrollRequest;
    if (!scroller || verticalPercent == winrt::ScrollPatternIdentifiers::NoScroll())
    {
        inner.SetScrollPercent(horizontalPercent, verticalPercent);
        return;
    }

    const double oldExtent = scroller.ExtentHeight();
    const bool toEnd = verticalPercent >= 100.0 - 1e-9;
    // Keep far-edge anchoring as the extent grows, but not a row anchor that can undo the explicit
    // scroll when re-measured. A ratio of 1 still selects row anchors before reaching the far edge.
    auto const anchorRatioProperty = winrt::ScrollViewer::VerticalAnchorRatioProperty();
    auto const localAnchorRatio = scroller.ReadLocalValue(anchorRatioProperty);
    winrt::ScrollViewer::AnchorRequested_revoker endAnchorRequestedRevoker;
    if (toEnd)
    {
        scroller.VerticalAnchorRatio(1.0);
        endAnchorRequestedRevoker = scroller.AnchorRequested(winrt::auto_revoke,
            [this, request](winrt::ScrollViewer const&, winrt::AnchorRequestedEventArgs const& args)
            {
                if (request == m_scrollRequest)
                {
                    args.AnchorCandidates().Clear();
                }
            });
    }
    auto restoreAnchorRatio = gsl::finally([&]()
    {
        if (!toEnd)
        {
            return;
        }
        endAnchorRequestedRevoker.revoke();
        if (localAnchorRatio == winrt::DependencyProperty::UnsetValue())
        {
            scroller.ClearValue(anchorRatioProperty);
        }
        else
        {
            scroller.SetValue(anchorRatioProperty, localAnchorRatio);
        }
    });
    inner.SetScrollPercent(horizontalPercent, verticalPercent);
    scroller.UpdateLayout();
    if (toEnd)
    {
        // Each pass realizes rows nearer the end, so the extent converges on the true one; keep going
        // while a pass still moves it. The cap only guards against a layout that never settles.
        double lastExtent = -1.0;
        double lastOffset = -1.0;
        for (int attempt = 0; attempt < 32 && request == m_scrollRequest && !IsLastRowAtBottom(); ++attempt)
        {
            const double extent = scroller.ExtentHeight();
            const double offset = scroller.VerticalOffset();
            if (!inner.VerticallyScrollable() || (extent == lastExtent && offset == lastOffset))
            {
                break;
            }
            lastExtent = extent;
            lastOffset = offset;
            inner.SetScrollPercent(winrt::ScrollPatternIdentifiers::NoScroll(), 100.0);
            scroller.UpdateLayout();
        }
    }
    else if (request == m_scrollRequest && std::abs(scroller.ExtentHeight() - oldExtent) >= 0.5)
    {
        inner.SetScrollPercent(winrt::ScrollPatternIdentifiers::NoScroll(), verticalPercent);
        scroller.UpdateLayout();
    }
}

bool TableViewAutomationPeer::IsLastRowAtBottom()
{
    auto const impl = GetImpl();
    auto const scroller = impl ? impl->GetBodyScrollerInternal() : nullptr;
    auto const repeater = impl ? impl->GetRowsRepeaterInternal() : nullptr;
    auto const view = repeater ? repeater.ItemsSourceView() : nullptr;
    if (!scroller || !view || view.Count() == 0 || !(scroller.ViewportHeight() > 0.0))
    {
        return false;
    }

    auto const last = repeater.TryGetElement(view.Count() - 1).try_as<winrt::FrameworkElement>();
    if (!last || !(last.ActualHeight() > 0.0))
    {
        return false;
    }
    try
    {
        // Under half the range, so a sub-pixel range (e.g. 1px at 200%) never reads as both top and end.
        const double range = scroller.ScrollableHeight();
        const double tolerance = (std::min)(0.5, range / 2.0);
        const double bottom = last.TransformToVisual(scroller).TransformPoint({ 0.0f, 0.0f }).Y + last.ActualHeight();
        return range > 0.0 &&
            std::abs(bottom - scroller.ViewportHeight()) <= tolerance &&
            range - scroller.VerticalOffset() <= tolerance;
    }
    catch (winrt::hresult_error const&)
    {
        return false;
    }
}

winrt::IInspectable TableViewAutomationPeer::GetPatternCore(winrt::PatternInterface const& patternInterface)
{
    if (Owner().try_as<winrt::TableView>())
    {
        // Grid + Table are always advertised — they describe shape, not state.
        if (patternInterface == winrt::PatternInterface::Grid ||
            patternInterface == winrt::PatternInterface::Table)
        {
            return *this;
        }

        // ItemContainer lets AT clients enumerate beyond realized rows.
        if (patternInterface == winrt::PatternInterface::ItemContainer)
        {
            return *this;
        }

        // Selection is advertised only when the control can actually select. Advertising it while
        // SelectionMode is None would tell an AT client the grid is selectable when every Select()
        // it issues would be refused.
        if (patternInterface == winrt::PatternInterface::Selection)
        {
            if (auto const impl = GetImpl(); impl && impl->CanSelectRows())
            {
                return *this;
            }
        }

        if (patternInterface == winrt::PatternInterface::Scroll && GetBodyScrollProvider())
        {
            return *this;
        }
    }

    return __super::GetPatternCore(patternInterface);
}

hstring TableViewAutomationPeer::GetClassNameCore()
{
    return winrt::hstring_name_of<winrt::TableView>();
}

winrt::AutomationControlType TableViewAutomationPeer::GetAutomationControlTypeCore()
{
    return winrt::AutomationControlType::DataGrid;
}

// The default bounds include cache rows the scroller clips; best-effort clip to the layout box.
winrt::Rect TableViewAutomationPeer::GetBoundingRectangleCore()
{
    auto const bounds = __super::GetBoundingRectangleCore();
    if (bounds.Width <= 0.0f || bounds.Height <= 0.0f)
    {
        return bounds;
    }

    auto const owner = Owner().try_as<winrt::FrameworkElement>();
    if (!owner || !owner.XamlRoot())
    {
        return bounds;
    }

    const winrt::Rect localBounds{
        0.0f,
        0.0f,
        static_cast<float>(owner.ActualWidth()),
        static_cast<float>(owner.ActualHeight()) };
    if (localBounds.Width <= 0.0f || localBounds.Height <= 0.0f)
    {
        return bounds;
    }

    winrt::Rect layoutBounds{};
    try
    {
        layoutBounds = SharedHelpers::ConvertDipsToPhysical(
            owner, owner.TransformToVisual(nullptr).TransformBounds(localBounds));
    }
    catch (winrt::hresult_error const&)
    {
        // TransformToVisual throws while the owner is leaving the tree (teardown, window close).
        return bounds;
    }

    // Intersect reports no overlap as RectHelper::Empty() (infinite extents); never return that.
    auto const clipped = winrt::RectHelper::Intersect(bounds, layoutBounds);
    if (!(clipped.Width > 0.0f) || !(clipped.Height > 0.0f) ||
        !std::isfinite(clipped.X) || !std::isfinite(clipped.Y) ||
        !std::isfinite(clipped.Width) || !std::isfinite(clipped.Height))
    {
        return bounds;
    }

    return clipped;
}

void TableViewAutomationPeer::RaiseStructureChangedForSortChange()
{
    // Same children, new order.
    RaiseStructureChanged(winrt::AutomationStructureChangeType::ChildrenReordered);
}

void TableViewAutomationPeer::RaiseStructureChangedForVirtualizationReset()
{
    // Membership or bucketing changed, so any cached child could be gone.
    RaiseStructureChanged(winrt::AutomationStructureChangeType::ChildrenInvalidated);
}

void TableViewAutomationPeer::RaiseStructureChangedForGroupExpansion()
{
    RaiseStructureChanged(winrt::AutomationStructureChangeType::ChildrenInvalidated);
}

void TableViewAutomationPeer::RaiseStructureChangedForColumnsChange()
{
    // A column isn't a child of this peer, so ChildAdded/ChildRemoved don't apply.
    RaiseStructureChanged(winrt::AutomationStructureChangeType::ChildrenInvalidated);
}

void TableViewAutomationPeer::RaiseStructureChanged(winrt::AutomationStructureChangeType const& structureChangeType)
{
    RaiseStructureChangedEvent(structureChangeType, nullptr);
}

com_ptr<TableView> TableViewAutomationPeer::GetImpl()
{
    com_ptr<TableView> impl = nullptr;

    if (auto const tableView = Owner().try_as<winrt::TableView>())
    {
        impl = winrt::get_self<TableView>(tableView)->get_strong();
    }

    return impl;
}

int32_t TableViewAutomationPeer::RowCount()
{
    if (auto const impl = GetImpl())
    {
        return impl->GetRowCountInternal();
    }
    return 0;
}

int32_t TableViewAutomationPeer::ColumnCount()
{
    if (auto const tableView = Owner().try_as<winrt::TableView>())
    {
        if (auto const cols = tableView.Columns())
        {
            return CountVisibleColumns(cols);
        }
    }
    return 0;
}

winrt::IRawElementProviderSimple TableViewAutomationPeer::GetItem(int32_t row, int32_t column)
{
    if (row < 0 || column < 0)
    {
        return nullptr;
    }

    auto const impl = GetImpl();
    if (!impl)
    {
        return nullptr;
    }

    if (row >= impl->GetRowCountInternal() || column >= ColumnCount())
    {
        return nullptr;
    }

    auto repeater = impl->GetRowsRepeaterInternal();
    if (!repeater)
    {
        return nullptr;
    }

    winrt::UIElement element{ nullptr };
    TableView::MadeRowsAnchor madeAnchor{ *impl };
    try
    {
        element = repeater.TryGetElement(row);
    }
    catch (...)
    {
        return nullptr;
    }

    if (!element)
    {
        // Bounded realization — realize ONLY the single requested row (not a scan)
        // so IGridProvider.GetItem honors the UIA grid contract (Narrator cell addressing)
        // without force-realizing the whole dataset.
        // Full sweep-virtualization would require exposing VirtualizedItemPattern.
        try
        {
            element = madeAnchor.GetOrCreate(repeater, row);
        }
        catch (...)
        {
            return nullptr;
        }
    }

    if (!element)
    {
        return nullptr;
    }

    if (auto const header = element.try_as<winrt::TableViewGroupHeader>())
    {
        if (auto const headerPeer = ElementItemPeer(header))
        {
            return ProviderFromPeer(headerPeer);
        }
        return nullptr;
    }

    auto const rowElement = element.try_as<winrt::TableViewRow>();
    if (!rowElement)
    {
        return nullptr;
    }

    auto const rowImpl = winrt::get_self<TableViewRow>(rowElement);
    if (!rowImpl)
    {
        return nullptr;
    }

    auto cellsHost = rowImpl->GetCellsHostPanelInternal();
    if (!cellsHost)
    {
        return nullptr;
    }

    auto const cellChildren = cellsHost.Children();
    const int32_t childIndex = VisibleColumnToChildIndex(cellChildren, column);
    if (childIndex < 0)
    {
        return nullptr;
    }

    auto cellElement = cellChildren.GetAt(childIndex).try_as<winrt::UIElement>();
    if (!cellElement)
    {
        return nullptr;
    }

    // The made row recycles once released, so hand out a peer that resolves the cell on use.
    if (madeAnchor)
    {
        if (auto const owningColumn = rowImpl->GetCellOwningColumn(cellElement))
        {
            return ProviderFromPeer(GetOrCreateCellItemPeer(*impl, row, owningColumn));
        }
        return nullptr;
    }

    if (auto const cellFE = cellElement.try_as<winrt::FrameworkElement>())
    {
        // Route through the row peer so Grid.GetItem and tree navigation share provider identity.
        if (auto const rowPeer = winrt::FrameworkElementAutomationPeer::CreatePeerForElement(rowElement)
                .try_as<winrt::TableViewRowAutomationPeer>())
        {
            if (auto const cellPeer = winrt::get_self<TableViewRowAutomationPeer>(rowPeer)
                    ->GetOrCreateCellPeer(cellFE))
            {
                return ProviderFromPeer(cellPeer);
            }
        }

        // A fresh peer would not match editing/tree navigation; custom row peers may expose no item.
    }
    return nullptr;
}

winrt::RowOrColumnMajor TableViewAutomationPeer::RowOrColumnMajor()
{
    // Tabular data flows row-by-row across columns — narrators reading
    // sequentially consume rows in order, so RowMajor matches the visual model.
    return winrt::RowOrColumnMajor::RowMajor;
}

winrt::com_array<winrt::IRawElementProviderSimple> TableViewAutomationPeer::GetRowHeaders()
{
    // TableView has no row-header element; data rows are reached through Grid.GetItem.
    return {};
}

// ----- ISelectionProvider -----

winrt::com_array<winrt::IRawElementProviderSimple> TableViewAutomationPeer::GetSelection()
{
    auto const impl = GetImpl();
    if (!impl || !impl->CanSelectRows())
    {
        m_selectedItemPeerCache.clear();
        return {};
    }

    const int32_t selectedIndex = impl->SelectedIndexInternal();
    if (selectedIndex < 0)
    {
        m_selectedItemPeerCache.clear();
        return {};
    }

    // A UIA read must not realize the row: it would become the repeater's anchor and move the viewport.
    std::vector<winrt::IRawElementProviderSimple> selection;
    std::vector<tracker_ref<winrt::AutomationPeer>> liveCache;
    if (auto const repeater = impl->GetRowsRepeaterInternal())
    {
        winrt::AutomationPeer peer{ nullptr };
        winrt::IInspectable item{ nullptr };
        auto const view = repeater.ItemsSourceView();
        const bool hasSelectedIndex = view && selectedIndex < view.Count();
        if (hasSelectedIndex)
        {
            item = impl->UnwrapDataItem(view.GetAt(selectedIndex));
        }
        auto const rowElement = repeater.TryGetElement(selectedIndex);
        if (rowElement)
        {
            peer = ElementItemPeer(rowElement);
        }

        // Kept while its row is realized too, so a held item keeps one RuntimeId as it scrolls in and out.
        winrt::AutomationPeer itemPeer{ nullptr };
        if (hasSelectedIndex)
        {
            itemPeer = GetOrCreateSelectedItemPeer(*impl, item, selectedIndex, !rowElement /* create */);
        }
        if (itemPeer)
        {
            liveCache.emplace_back(this, itemPeer);
            if (!peer)
            {
                peer = itemPeer;
            }
        }

        // An empty selection is a valid answer; an array holding a null provider is not.
        if (peer)
        {
            if (auto const provider = ProviderFromPeer(peer))
            {
                selection.push_back(provider);
            }
        }
    }

    m_selectedItemPeerCache = std::move(liveCache);
    return winrt::com_array(selection);
}

winrt::AutomationPeer TableViewAutomationPeer::GetOrCreateSelectedItemPeer(TableView& table, winrt::IInspectable const& item, int32_t index, bool create)
{
    winrt::AutomationPeer peer{ nullptr };
    for (auto const& cached : m_selectedItemPeerCache)
    {
        // Only TableViewRowItemAutomationPeer instances are cached, so get_self on the provider is valid.
        if (auto const provider = cached.get().try_as<winrt::IVirtualizedItemProvider>();
            provider && winrt::get_self<TableViewRowItemAutomationPeer>(provider)->TryRebind(item, index))
        {
            peer = cached.get();
            break;
        }
    }

    if (!peer)
    {
        if (!create)
        {
            return nullptr;
        }
        auto const repeater = table.GetRowsRepeaterInternal();
        const bool byIndex = !item || !TableView::SameInspectableIdentity(
            item, table.UnwrapDataItem(repeater.ItemsSourceView().GetAt(index)));
        peer = winrt::make_self<TableViewRowItemAutomationPeer>(
            table.get_strong().as<winrt::TableView>(), item, index, byIndex).as<winrt::AutomationPeer>();
        TrackRowItemPeer(peer);
    }

    winrt::get_self<TableViewRowItemAutomationPeer>(peer.as<winrt::IVirtualizedItemProvider>())->RefreshParent();
    return peer;
}

winrt::AutomationPeer TableViewAutomationPeer::CreateRowItemPeerInternal(winrt::TableView const& table, winrt::TableViewRow const& row)
{
    auto const peer = winrt::make_self<TableViewRowItemAutomationPeer>(table, row);
    peer->ParentToTable();
    if (auto const tablePeer = winrt::FrameworkElementAutomationPeer::FromElement(table).try_as<winrt::TableViewAutomationPeer>())
    {
        winrt::get_self<TableViewAutomationPeer>(tablePeer)->TrackRowItemPeer(peer.as<winrt::AutomationPeer>());
    }
    return peer.as<winrt::AutomationPeer>();
}

namespace
{
    // Bounds the enumerated peer caches; an AT client walks items in order, so recent ones are reused.
    constexpr size_t c_maxEnumeratedItemPeers = 16;

    // Only TableViewRowItemAutomationPeer instances are cached, so get_self on the provider is valid.
    TableViewRowItemAutomationPeer* RowItemPeerFrom(winrt::AutomationPeer const& peer)
    {
        return winrt::get_self<TableViewRowItemAutomationPeer>(peer.as<winrt::IVirtualizedItemProvider>());
    }

    TableViewCellItemAutomationPeer* CellItemPeerFrom(winrt::AutomationPeer const& peer)
    {
        return winrt::get_self<TableViewCellItemAutomationPeer>(peer.as<winrt::IGridItemProvider>());
    }
}

void TableViewAutomationPeer::TrackRowItemPeer(winrt::AutomationPeer const& peer)
{
    std::erase_if(m_rowItemPeers, [](auto const& weak) { return !weak.get(); });
    m_rowItemPeers.push_back(winrt::make_weak(peer));
}

std::vector<winrt::AutomationPeer> TableViewAutomationPeer::LiveRowItemPeers() const
{
    std::vector<winrt::AutomationPeer> peers;
    for (auto const& weak : m_rowItemPeers)
    {
        if (auto const peer = weak.get())
        {
            peers.push_back(peer);
        }
    }
    return peers;
}

void TableViewAutomationPeer::CaptureRowItemExpansionStates()
{
    ProcessRowItemExpansionStates(false);
}

void TableViewAutomationPeer::RaiseRowItemExpansionEvents()
{
    ProcessRowItemExpansionStates(true);
}

void TableViewAutomationPeer::ProcessRowItemExpansionStates(bool raiseEvents)
{
    auto const peers = LiveRowItemPeers();
    auto const table = Owner().try_as<winrt::TableView>();
    if (!table || peers.empty())
    {
        return;
    }
    auto const tableImpl = winrt::get_self<TableView>(table);
    RowItemIndexLookup lookup;
    std::optional<uint64_t> sourceVersion;
    for (auto const& peer : peers)
    {
        try
        {
            const auto version = tableImpl->RowsSourceVersionInternal();
            if (!sourceVersion || *sourceVersion != version)
            {
                lookup.clear();
                auto const repeater = tableImpl->GetRowsRepeaterInternal();
                auto const view = repeater ? repeater.ItemsSourceView() : nullptr;
                if (!view)
                {
                    return;
                }
                for (int32_t index = 0, count = view.Count(); index < count; ++index)
                {
                    TableViewTestHooks::NoteRowItemExpansionLookup();
                    auto const item = tableImpl->UnwrapDataItem(view.GetAt(index));
                    lookup[TableViewRowFlattener::ObjectIdentity(item)].push_back(index);
                }
                if (version != tableImpl->RowsSourceVersionInternal())
                {
                    throw winrt::hresult_error(E_CHANGED_STATE);
                }
                sourceVersion = version;
            }
            raiseEvents ? RowItemPeerFrom(peer)->RaiseExpansionEvent(lookup) :
                RowItemPeerFrom(peer)->CaptureExpansionState(lookup);
        }
        catch (winrt::hresult_error const&)
        {
            sourceVersion.reset();
            TVDiag::LogRetailF(L"[TableView] An item peer's expansion state could not be processed (HRESULT 0x%08X).",
                static_cast<unsigned int>(winrt::to_hresult()));
        }
    }
}

winrt::AutomationPeer TableViewAutomationPeer::GetOrCreateEnumeratedItemPeer(TableView& table, int32_t index)
{
    // Pruned here: a peer whose item left the source can never be handed out again.
    std::erase_if(m_enumeratedItemPeerCache, [](auto const& cached) { return RowItemPeerFrom(cached.get())->SourceIndex() < 0; });

    winrt::AutomationPeer peer{ nullptr };
    for (auto const& cached : m_enumeratedItemPeerCache)
    {
        if (RowItemPeerFrom(cached.get())->SourceIndex() == index)
        {
            peer = cached.get();
            break;
        }
    }

    if (!peer)
    {
        auto const view = table.GetRowsRepeaterInternal().ItemsSourceView();
        auto const item = table.UnwrapDataItem(view.GetAt(index));
        // Boxed values get a new box from each GetAt, so they are tracked by index.
        const bool byIndex = !item || !TableView::SameInspectableIdentity(item, table.UnwrapDataItem(view.GetAt(index)));
        peer = winrt::make_self<TableViewRowItemAutomationPeer>(
            table.get_strong().as<winrt::TableView>(), item, index, byIndex, true /* enumerated */).as<winrt::AutomationPeer>();
        TrackRowItemPeer(peer);
        if (m_enumeratedItemPeerCache.size() >= c_maxEnumeratedItemPeers)
        {
            m_enumeratedItemPeerCache.erase(m_enumeratedItemPeerCache.begin());
        }
        m_enumeratedItemPeerCache.emplace_back(this, peer);
    }

    RowItemPeerFrom(peer)->RefreshParent();
    return peer;
}

winrt::AutomationPeer TableViewAutomationPeer::GetOrCreateCellItemPeer(TableView& table, int32_t index, winrt::TableViewColumn const& column)
{
    std::erase_if(m_cellItemPeerCache, [](auto const& cached) { return CellItemPeerFrom(cached.get())->SourceIndex() < 0; });

    winrt::AutomationPeer peer{ nullptr };
    for (auto const& cached : m_cellItemPeerCache)
    {
        if (CellItemPeerFrom(cached.get())->Matches(index, column))
        {
            peer = cached.get();
            break;
        }
    }

    if (!peer)
    {
        winrt::com_ptr<TableViewRowItemAutomationPeer> rowItem;
        rowItem.copy_from(RowItemPeerFrom(GetOrCreateEnumeratedItemPeer(table, index)));
        peer = winrt::make_self<TableViewCellItemAutomationPeer>(rowItem, column).as<winrt::AutomationPeer>();
        if (m_cellItemPeerCache.size() >= c_maxEnumeratedItemPeers)
        {
            m_cellItemPeerCache.erase(m_cellItemPeerCache.begin());
        }
        m_cellItemPeerCache.emplace_back(this, peer);
    }

    CellItemPeerFrom(peer)->RefreshParent();
    return peer;
}

bool TableViewAutomationPeer::CanSelectMultiple()
{
    // GetSelection below must return every selected row once this can be true.
    auto const impl = GetImpl();
    return impl && impl->CanSelectMultipleRows();
}

bool TableViewAutomationPeer::IsSelectionRequired()
{
    // Selection can always be empty: TableView never forces a row to stay selected.
    return false;
}

winrt::com_array<winrt::IRawElementProviderSimple> TableViewAutomationPeer::GetColumnHeaders()
{
    std::vector<winrt::IRawElementProviderSimple> headers;
    std::vector<ColumnHeaderPeerCacheEntry> liveCache;

    // Key off visible logical Columns() so headers enumerate before templates realize. Hidden column
    // headers report none, matching each cell's GetColumnHeaderItems.
    if (auto const tableView = Owner().try_as<winrt::TableView>();
        tableView && winrt::get_self<TableView>(tableView)->AreColumnHeadersShownInternal())
    {
        if (auto const columns = tableView.Columns())
        {
            const auto count = columns.Size();
            std::vector<winrt::TableViewColumn> seenColumns;
            headers.reserve(count);
            liveCache.reserve(count);
            seenColumns.reserve(count);
            for (uint32_t i = 0; i < count; i++)
            {
                auto const column = columns.GetAt(i);
                if (!IsVisibleColumn(column))
                {
                    continue;
                }
                if (std::find(seenColumns.begin(), seenColumns.end(), column) != seenColumns.end())
                {
                    continue;
                }
                seenColumns.push_back(column);

                auto headerPeer = GetOrCreateColumnHeaderPeer(tableView, column);
                if (!headerPeer)
                {
                    continue;
                }

                if (auto const headerAutomationPeer = headerPeer.try_as<winrt::TableViewColumnHeaderAutomationPeer>();
                    headerAutomationPeer &&
                    winrt::get_self<TableViewColumnHeaderAutomationPeer>(headerAutomationPeer)->IsTableViewOwned())
                {
                    liveCache.emplace_back(this, column, headerPeer);
                }

                // A provider array must not contain nulls - UIA marshals every element.
                if (auto const provider = ProviderFromPeer(headerPeer))
                {
                    headers.push_back(provider);
                }
            }
        }
    }

    // Replacing the cache wholesale drops peers for columns that are gone or no longer visible.
    m_columnHeaderPeerCache = std::move(liveCache);

    return winrt::com_array(headers);
}

winrt::AutomationPeer TableViewAutomationPeer::GetOrCreateColumnHeaderPeer(
    winrt::TableView const& tableView,
    winrt::TableViewColumn const& column)
{
    if (!tableView || !column ||
        winrt::get_self<TableViewColumn>(column)->GetOwningTableView() != tableView)
    {
        return nullptr;
    }

    if (auto const host = winrt::get_self<TableView>(tableView)->GetHeaderHostInternal())
    {
        if (auto const header = TableViewCellsPanel::CellForColumn(host, column))
        {
            m_columnHeaderPeerCache.erase(
                std::remove_if(
                    m_columnHeaderPeerCache.begin(),
                    m_columnHeaderPeerCache.end(),
                    [column](ColumnHeaderPeerCacheEntry const& entry)
                    {
                        return !entry.peer || !entry.column.get() || entry.column.get() == column;
                    }),
                m_columnHeaderPeerCache.end());

            return winrt::FrameworkElementAutomationPeer::CreatePeerForElement(header);
        }
    }

    for (auto const& entry : m_columnHeaderPeerCache)
    {
        if (entry.peer && entry.column.get() == column)
        {
            return entry.peer.get();
        }
    }

    winrt::AutomationPeer const peer = winrt::make<TableViewColumnHeaderAutomationPeer>(tableView, column);
    peer.SetParent(*this);

    m_columnHeaderPeerCache.erase(
        std::remove_if(
            m_columnHeaderPeerCache.begin(),
            m_columnHeaderPeerCache.end(),
            [](ColumnHeaderPeerCacheEntry const& entry) { return !entry.peer || !entry.column.get(); }),
        m_columnHeaderPeerCache.end());

    m_columnHeaderPeerCache.emplace_back(this, column, peer);
    return peer;
}

static winrt::hstring StringPropertyValue(winrt::IInspectable const& value)
{
    if (auto const propValue = value.try_as<winrt::IPropertyValue>())
    {
        if (propValue.Type() == winrt::PropertyType::String)
        {
            return propValue.GetString();
        }
    }

    return {};
}

static bool TryGetControlTypePropertyValue(winrt::IInspectable const& value, winrt::AutomationControlType& controlType)
{
    if (auto const propValue = value.try_as<winrt::IPropertyValue>())
    {
        if (propValue.Type() == winrt::PropertyType::Int32)
        {
            controlType = static_cast<winrt::AutomationControlType>(propValue.GetInt32());
            return true;
        }
    }

    return false;
}

static bool MatchesItemName(
    TableView& table,
    winrt::IInspectable const& item,
    winrt::UIElement const& element,
    winrt::hstring const& requested,
    std::optional<DisplayMemberNameComposer>& composer)
{
    if (element)
    {
        if (auto const peer = winrt::FrameworkElementAutomationPeer::CreatePeerForElement(element))
        {
            return peer.GetName() == requested;
        }
        return false;
    }
    if (auto const group = TryGetGroupedEntry(item))
    {
        auto const name = table.GetGroupHeaderNameCandidate(*group);
        return !name.empty() && name == requested;
    }
    // Same name an unrealized row's peer reports (GetNameCore).
    auto const dataItem = table.UnwrapDataItem(item);
    if (!composer)
    {
        composer.emplace(table);
    }
    auto name = composer->Compose(dataItem);
    if (name.empty())
    {
        name = ItemToName(dataItem);
    }
    return !name.empty() && name == requested;
}

winrt::IRawElementProviderSimple TableViewAutomationPeer::FindItemByProperty(
    winrt::IRawElementProviderSimple const& startAfter,
    winrt::AutomationProperty const& property,
    winrt::IInspectable const& value)
{
    // Name, ClassName and ControlType can identify virtualized candidates from item data.
    // Realize a matching candidate before returning its provider.
    if (property == winrt::TogglePatternIdentifiers::ToggleStateProperty())
    {
        return nullptr;
    }

    // Walk the source so AT clients can navigate past realized rows.
    auto const impl = GetImpl();
    if (!impl)
    {
        return nullptr;
    }

    auto repeater = impl->GetRowsRepeaterInternal();
    if (!repeater)
    {
        return nullptr;
    }

    auto sourceView = repeater.ItemsSourceView();
    if (!sourceView)
    {
        return nullptr;
    }

    const int32_t count = sourceView.Count();
    if (count <= 0)
    {
        return nullptr;
    }

    int32_t startIndex = -1;
    if (startAfter)
    {
        // Any repeater child is a valid anchor. Matching only TableViewRow restarted grouping
        // enumeration at item 0, so clients never advanced past the first group header.
        bool resolved = false;
        auto const startPeer = PeerFromProvider(startAfter);
        if (auto const startElementPeer = startPeer.try_as<winrt::FrameworkElementAutomationPeer>())
        {
            if (auto const ownerElement = startElementPeer.Owner().try_as<winrt::UIElement>())
            {
                if (const int32_t index = repeater.GetElementIndex(ownerElement); index >= 0)
                {
                    startIndex = index;
                    resolved = true;
                }
            }
        }
        else if (auto const container = TryGetBoundContainer(startPeer))
        {
            startIndex = repeater.GetElementIndex(container);
            resolved = startIndex >= 0;
        }
        else if (auto const itemPeer = startPeer.try_as<ITableViewItemAutomationPeerAccess>())
        {
            // A container-free row peer: selected, or handed out by an earlier enumeration.
            startIndex = itemPeer->GetSourceIndex(impl->get_strong().as<::IUnknown>().get());
            resolved = startIndex >= 0;
        }

        // An unresolvable startAfter - virtualized away, or not one of ours - must not degrade to
        // "start from the beginning": that turns a wrong answer into an enumeration that never ends.
        if (!resolved)
        {
            return nullptr;
        }
    }

    // Null property means "return the next item" per IItemContainerProvider.
    const bool matchAny = !property;
    // Built on the first unrealized row a Name search reaches, then reused for the rest of the scan.
    std::optional<DisplayMemberNameComposer> nameComposer;

    for (int32_t i = startIndex + 1; i < count; ++i)
    {
        winrt::IInspectable item{ nullptr };
        try
        {
            item = sourceView.GetAt(i);
        }
        catch (...)
        {
            // Source can throw on out-of-bounds during a concurrent edit; bail.
            continue;
        }

        bool isMatch = matchAny;
        if (!matchAny)
        {
            // Realized row peer names override item text for custom AutomationProperties.Name.
            if (property == winrt::AutomationElementIdentifiers::NameProperty())
            {
                isMatch = MatchesItemName(*impl, item, repeater.TryGetElement(i), StringPropertyValue(value), nameComposer);
            }
            // Match only explicit row AutomationId values; defaults are empty.
            else if (property == winrt::AutomationElementIdentifiers::AutomationIdProperty())
            {
                hstring requested = StringPropertyValue(value);

                hstring candidate;
                if (auto rowElement = repeater.TryGetElement(i))
                {
                    if (auto rowPeer = winrt::FrameworkElementAutomationPeer::CreatePeerForElement(rowElement))
                    {
                        candidate = rowPeer.GetAutomationId();
                    }
                }
                isMatch = (candidate == requested);
            }
            // ClassName — match by the row peer class name.
            else if (property == winrt::AutomationElementIdentifiers::ClassNameProperty())
            {
                hstring requested = StringPropertyValue(value);
                hstring candidate = TryGetGroupedEntry(item)
                    ? winrt::hstring{ L"TableViewGroupHeader" }
                    : winrt::hstring_name_of<winrt::TableViewRow>();
                if (auto rowElement = repeater.TryGetElement(i))
                {
                    if (auto rowPeer = ElementItemPeer(rowElement))
                    {
                        candidate = rowPeer.GetClassName();
                    }
                }
                isMatch = (candidate == requested);
            }
            // ControlType — match by the row peer control type.
            else if (property == winrt::AutomationElementIdentifiers::ControlTypeProperty())
            {
                winrt::AutomationControlType requested{};
                if (TryGetControlTypePropertyValue(value, requested))
                {
                    auto candidate = TryGetGroupedEntry(item)
                        ? winrt::AutomationControlType::Group
                        : winrt::AutomationControlType::DataItem;
                    if (auto rowElement = repeater.TryGetElement(i))
                    {
                        if (auto rowPeer = ElementItemPeer(rowElement))
                        {
                            candidate = rowPeer.GetAutomationControlType();
                        }
                    }
                    isMatch = (candidate == requested);
                }
            }
            // ItemType — match by item type string (e.g., "DataRow").
            else if (property == winrt::AutomationElementIdentifiers::ItemTypeProperty())
            {
                hstring requested;
                if (auto const valueString = value.try_as<winrt::IPropertyValue>())
                {
                    if (valueString.Type() == winrt::PropertyType::String)
                    {
                        requested = valueString.GetString();
                    }
                }

                hstring candidate = L"DataRow";
                isMatch = (candidate == requested);
            }
            // Unsupported properties stop the scan rather than looping indefinitely.
            else
            {
                return nullptr;
            }
        }

        if (!isMatch)
        {
            continue;
        }

        auto rowElement = repeater.TryGetElement(i);
        TableView::MadeRowsAnchor madeAnchor{ *impl };
        if (!rowElement)
        {
            try
            {
                rowElement = madeAnchor.GetOrCreate(repeater, i);
            }
            catch (...)
            {
                continue;
            }
        }

        if (rowElement)
        {
            if (property == winrt::AutomationElementIdentifiers::NameProperty() &&
                !MatchesItemName(*impl, item, rowElement, StringPropertyValue(value), nameComposer))
            {
                continue;
            }

            if (auto rowPeer = ElementItemPeer(rowElement))
            {
                if (property == winrt::AutomationElementIdentifiers::ClassNameProperty() &&
                    rowPeer.GetClassName() != StringPropertyValue(value))
                {
                    continue;
                }
                if (property == winrt::AutomationElementIdentifiers::ControlTypeProperty())
                {
                    winrt::AutomationControlType requested{};
                    if (!TryGetControlTypePropertyValue(value, requested) ||
                        rowPeer.GetAutomationControlType() != requested)
                    {
                        continue;
                    }
                }

                return ProviderFromPeer(rowPeer);
            }
        }
    }

    return nullptr;
}
