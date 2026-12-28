// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

// Tree rows: the nodes of a view that builds a hierarchy (ICollectionViewHierarchy). The view owns the tree (keys,
// filter, sort); this only lays out the visible nodes, follows the node lists it shows, and keeps expansion intent.

#include "pch.h"
#include "common.h"
#include "TableViewRowFlattener.h"
#include "ShapingHelpers.h"
#include "ShapingRevoke.h"
#include "TVDiag.h"
#include "TrackedRowsVector.h"

#include <algorithm>
#include <iterator>
#include <string>

namespace
{
    using NodeList = winrt::Windows::Foundation::Collections::IObservableVector<winrt::IInspectable>;
    using ViewNode = winrt::Microsoft::UI::Xaml::Data::ICollectionViewNode;

    constexpr std::wstring_view c_nodeKeyPrefix{ L"node:" };

    winrt::com_ptr<ICollectionViewNodeBatch> NodeRowsOf(NodeList const& list)
    {
        return list ? list.try_as<ICollectionViewNodeBatch>() : nullptr;
    }

    // Drops the references a row read in bulk holds; each field is cleared, so this can run twice.
    void ReleaseRow(CollectionViewNodeInfo& row) noexcept
    {
        if (auto const item = std::exchange(row.Item, nullptr))
        {
            item->Release();
        }
        if (auto const key = std::exchange(row.Key, nullptr))
        {
            key->Release();
        }
    }
    // A list's rows read a chunk at a time; the ones not taken yet are released with it.
    class NodeRowBuffer
    {
    public:
        NodeRowBuffer() = default;
        NodeRowBuffer(NodeRowBuffer&&) noexcept = default;
        NodeRowBuffer(NodeRowBuffer const&) = delete;
        NodeRowBuffer& operator=(NodeRowBuffer const&) = delete;
        NodeRowBuffer& operator=(NodeRowBuffer&&) = delete;

        ~NodeRowBuffer()
        {
            Clear();
        }

        // The row at index; the caller takes its references. Rows are taken in order, up to end.
        CollectionViewNodeInfo& Take(ICollectionViewNodeBatch* rows, uint32_t index, uint32_t end)
        {
            if (m_rows.empty() || index < m_first || index - m_first >= m_rows.size())
            {
                Clear();
                m_rows.resize((std::min)(c_chunk, end - index));
                winrt::check_hresult(rows->GetNodeInfos(index, static_cast<uint32_t>(m_rows.size()), m_rows.data()));
                m_first = index;
            }
            m_next = static_cast<size_t>(index - m_first) + 1;
            return m_rows[m_next - 1];
        }

    private:
        void Clear() noexcept
        {
            for (size_t i = m_next; i < m_rows.size(); ++i)
            {
                ReleaseRow(m_rows[i]);
            }
            m_rows.clear();
            m_next = 0;
        }

        static constexpr uint32_t c_chunk = 256;
        std::vector<CollectionViewNodeInfo> m_rows;
        uint32_t m_first{ 0 };
        size_t m_next{ 0 };
    };

    // Above this run length, one Reset beats per-row splice notifications.
    constexpr int32_t c_maxSpliceRows{ 64 };

    // A node key's text: on the stack unless it is long.
    class KeyText
    {
    public:
        void Append(wchar_t c)
        {
            Append(std::wstring_view{ &c, 1 });
        }

        void Append(std::wstring_view text)
        {
            if (m_long.empty() && m_size + text.size() <= std::size(m_buffer))
            {
                std::copy(text.begin(), text.end(), m_buffer + m_size);
                m_size += text.size();
                return;
            }
            if (m_long.empty())
            {
                m_long.assign(m_buffer, m_size);
            }
            m_long.append(text);
        }

        std::wstring_view View() const
        {
            return m_long.empty() ? std::wstring_view{ m_buffer, m_size } : std::wstring_view{ m_long };
        }

        winrt::hstring ToHString() const
        {
            return winrt::hstring{ View() };
        }

    private:
        wchar_t m_buffer[48]{};
        size_t m_size{ 0 };
        std::wstring m_long;
    };

    void AppendDecimal(KeyText& out, uint64_t value, bool isNegative)
    {
        // 20 digits hold any uint64_t.
        wchar_t digits[20]{};
        size_t start = std::size(digits);
        do
        {
            digits[--start] = static_cast<wchar_t>(L'0' + value % 10);
            value /= 10;
        } while (value != 0 && start > 0);
        if (isNegative)
        {
            out.Append(L'-');
        }
        out.Append(std::wstring_view{ digits + start, std::size(digits) - start });
    }

    void AppendSigned(KeyText& out, int64_t value)
    {
        AppendDecimal(out, value < 0 ? 0 - static_cast<uint64_t>(value) : static_cast<uint64_t>(value), value < 0);
    }

    // Appends "<type>:<value>" for a scalar key; false for any other object.
    bool AppendScalarKey(KeyText& out, winrt::IInspectable const& value)
    {
        using winrt::Windows::Foundation::PropertyType;
        auto const scalar = value.try_as<winrt::Windows::Foundation::IPropertyValue>();
        if (!scalar)
        {
            return false;
        }

        auto const type = scalar.Type();
        KeyText text;
        // The type is part of the key, as the view compares keys (Int32 5 and Int64 5 differ).
        AppendSigned(text, static_cast<int>(type));
        text.Append(L':');
        switch (type)
        {
        case PropertyType::String: text.Append(scalar.GetString()); break;
        case PropertyType::Boolean: text.Append(scalar.GetBoolean() ? L'1' : L'0'); break;
        case PropertyType::Char16: AppendDecimal(text, static_cast<uint32_t>(scalar.GetChar16()), false); break;
        case PropertyType::UInt8: AppendDecimal(text, scalar.GetUInt8(), false); break;
        case PropertyType::Int16: AppendSigned(text, scalar.GetInt16()); break;
        case PropertyType::UInt16: AppendDecimal(text, scalar.GetUInt16(), false); break;
        case PropertyType::Int32: AppendSigned(text, scalar.GetInt32()); break;
        case PropertyType::UInt32: AppendDecimal(text, scalar.GetUInt32(), false); break;
        case PropertyType::Int64: AppendSigned(text, scalar.GetInt64()); break;
        case PropertyType::UInt64: AppendDecimal(text, scalar.GetUInt64(), false); break;
        case PropertyType::Single:
        case PropertyType::Double:
        {
            // The bits, as the view compares them: decimal text would merge nearby values (1e-7 and 2e-7), and widening
            // a Single would merge its NaNs. -0 is 0.
            wchar_t buffer[17]{};
            if (type == PropertyType::Single)
            {
                float number = scalar.GetSingle();
                number = (number == 0) ? 0 : number;
                uint32_t bits = 0;
                static_assert(sizeof(bits) == sizeof(number));
                memcpy(&bits, &number, sizeof(bits));
                swprintf_s(buffer, L"%08x", bits);
            }
            else
            {
                double number = scalar.GetDouble();
                number = (number == 0) ? 0 : number;
                uint64_t bits = 0;
                static_assert(sizeof(bits) == sizeof(number));
                memcpy(&bits, &number, sizeof(bits));
                swprintf_s(buffer, L"%016llx", static_cast<unsigned long long>(bits));
            }
            text.Append(buffer);
            break;
        }
        case PropertyType::DateTime: AppendSigned(text, scalar.GetDateTime().time_since_epoch().count()); break;
        case PropertyType::TimeSpan: AppendSigned(text, scalar.GetTimeSpan().count()); break;
        case PropertyType::Guid:
        {
            wchar_t buffer[40]{};
            if (::StringFromGUID2(scalar.GetGuid(), buffer, ARRAYSIZE(buffer)) == 0)
            {
                return false;
            }
            text.Append(buffer);
            break;
        }
        default:
            return false;
        }
        out.Append(text.View());
        return true;
    }

    constexpr std::wstring_view c_itemKeyPrefix{ L"node:i" };

    // The lookup form of a key: "v" and a scalar's text, "o" and an object key's identity, or "i" and the item's
    // identity when there is no key.
    winrt::hstring ComposeNodeKey(std::wstring_view scalarText, winrt::IInspectable const& keyObject, winrt::IInspectable const& item)
    {
        KeyText text;
        text.Append(c_nodeKeyPrefix);
        if (!scalarText.empty())
        {
            text.Append(L'v');
            text.Append(scalarText);
        }
        else if (keyObject)
        {
            text.Append(L'o');
            text.Append(TableViewRowFlattener::ObjectIdentity(keyObject));
        }
        else
        {
            text.Append(L'i');
            text.Append(TableViewRowFlattener::ObjectIdentity(item));
        }
        return text.ToHString();
    }

    // A node's key in lookup form (ComposeNodeKey): a scalar by its text, another object by its identity, no key by the
    // item's identity.
    winrt::hstring NodeKeyOf(winrt::IInspectable const& key, winrt::IInspectable const& item)
    {
        if (!key)
        {
            return ComposeNodeKey({}, nullptr, item);
        }
        KeyText scalar;
        return AppendScalarKey(scalar, key) ? ComposeNodeKey(scalar.View(), nullptr, nullptr) : ComposeNodeKey({}, key, nullptr);
    }

    bool IsItemKey(winrt::hstring const& nodeKey)
    {
        return std::wstring_view{ nodeKey.c_str(), nodeKey.size() }.starts_with(c_itemKeyPrefix);
    }
}

size_t TableViewRowFlattener::HashNodeKey(winrt::hstring const& nodeKey) noexcept
{
    return std::hash<std::wstring_view>{}(std::wstring_view{ nodeKey.c_str(), nodeKey.size() });
}

bool TableViewRowFlattener::IsNodeKey(winrt::hstring const& key)
{
    const std::wstring_view view{ key.c_str(), key.size() };
    return view.size() > c_nodeKeyPrefix.size() && view.starts_with(c_nodeKeyPrefix);
}

// The node's Key in lookup form, so expansion survives the view recreating its nodes; a node without a key is
// addressed by its item (item: the one it holds now, when the node may not have it yet). One encoder for every view, so
// expansion intent keys alike whichever view a tree comes from.
winrt::hstring TableViewRowFlattener::NodeKeyFor(ViewNode const& node, winrt::IInspectable const& item) const
{
    auto const key = node.Key();
    return NodeKeyOf(key, key ? nullptr : (item ? item : node.Item()));
}

// The same key from a row read in bulk.
winrt::hstring TableViewRowFlattener::NodeKeyFor(CollectionViewNodeInfo const& data, winrt::IInspectable const& item)
{
    winrt::IInspectable key;
    winrt::copy_from_abi(key, data.Key);
    return NodeKeyOf(key, item);
}
bool TableViewRowFlattener::AttachViewNodesNow()
{
    if (!m_hierarchy)
    {
        return false;
    }

    NodeList nodes{ nullptr };
    try
    {
        // App code (an app's view): a PropertyChanged("CollectionNodes") it raises is attached after this one.
        m_attachingViewNodes = true;
        auto const done = wil::scope_exit([this]() noexcept { m_attachingViewNodes = false; });
        nodes = m_hierarchy.get().CollectionNodes();
    }
    catch (...)
    {
        TVDiag::LogRetailF(L"[TableView] The view's CollectionNodes could not be read (HRESULT 0x%08X); showing its items flat.",
            static_cast<unsigned int>(winrt::to_hresult()));
    }

    if (nodes == m_viewNodes.get())
    {
        return false;
    }

    if (m_viewNodes && m_viewNodesChangedToken.value)
    {
        ShapingHelpers::SafeRevokeWith([&] { m_viewNodes.get().VectorChanged(m_viewNodesChangedToken); });
    }
    if (m_viewItemsChangedToken.value)
    {
        ShapingHelpers::SafeRevokeWith([&] { m_view.get().VectorChanged(m_viewItemsChangedToken); });
    }
    RemoveRowsHandler(m_viewNodes.get(), m_viewNodeRowsToken);
    m_viewNodesChangedToken = {};
    m_viewItemsChangedToken = {};
    m_viewNodes.set(nodes);
    m_viewNodeRows.set(NodeRowsOf(nodes));
    m_hasNodeRows = static_cast<bool>(m_viewNodeRows);

    if (nodes)
    try
    {
        // Without the roots' reports the rows follow their nodes.
        m_hasNodeRows = m_hasNodeRows && AddRowsHandler(nodes, m_viewNodeRowsToken);
        std::weak_ptr<TableViewRowFlattener> weakThis = weak_from_this();
        m_viewNodesChangedToken = nodes.VectorChanged(
            [weakThis](NodeList const& sender, winrt::Windows::Foundation::Collections::IVectorChangedEventArgs const& args)
            {
                // The owner is released after the flattener, whose tracker references it owns.
                winrt::IInspectable owner{ nullptr };
                if (auto strongThis = weakThis.lock(); strongThis && (owner = strongThis->m_pinOwner()))
                {
                    strongThis->OnNodeListChanged(true /* isRoots */, sender, args);
                }
            });

        // A Replace that keeps the item's keys keeps its node; only the flat list says which item it now holds. The flat
        // list changes after the node lists, so it also ends a change whose node lists the rows could not follow.
        m_viewItemsChangedToken = m_view.get().VectorChanged(
            [weakThis](auto const&, winrt::Windows::Foundation::Collections::IVectorChangedEventArgs const& args)
            {
                winrt::IInspectable owner{ nullptr };
                if (auto strongThis = weakThis.lock(); strongThis && (owner = strongThis->m_pinOwner()))
                {
                    strongThis->OnViewItemsChanged(args);
                }
            });
    }
    catch (...)
    {
        // An app's list or view that refused a handler: its items are shown flat, and the next CollectionNodes change
        // attaches again (the list is not kept, so the same one is tried again).
        TVDiag::LogRetailF(L"[TableView] The view's CollectionNodes could not be followed (HRESULT 0x%08X); showing its items flat.",
            static_cast<unsigned int>(winrt::to_hresult()));
        if (m_viewNodesChangedToken.value)
        {
            ShapingHelpers::SafeRevokeWith([&] { nodes.VectorChanged(m_viewNodesChangedToken); });
        }
        RemoveRowsHandler(nodes, m_viewNodeRowsToken);
        m_viewNodesChangedToken = {};
        m_viewItemsChangedToken = {};
        m_viewNodes.set(nullptr);
        m_viewNodeRows.set(nullptr);
        m_hasNodeRows = false;
    }

    // Read again by the next Update.
    if (m_kind == Kind::Tree)
    {
        m_kind = Kind::None;
        m_rowMetadataStale = true;
    }
    m_filterExpansion.SetAllExpanded(true);
    return true;
}

struct TableViewRowFlattener::NodeRowsHandler : winrt::implements<NodeRowsHandler, ICollectionViewNodeBatchHandler>
{
    explicit NodeRowsHandler(std::weak_ptr<TableViewRowFlattener> flattener) : m_flattener(std::move(flattener)) {}

    HRESULT STDMETHODCALLTYPE OnHasChildrenChanged(UINT64 cookie, UINT32 index) noexcept override
    {
        winrt::IInspectable owner{ nullptr };
        auto const flattener = m_flattener.lock();
        if (!flattener || !(owner = flattener->m_pinOwner()))
        {
            // The table is gone: the list drops this handler.
            return RPC_E_DISCONNECTED;
        }
        try
        {
            flattener->OnNodeRowHasChildrenChanged(cookie, index);
        }
        catch (...)
        {
            // The rows may no longer follow the view: one rebuild on the next turn.
            TVDiag::LogRetailF(L"[TableView] A tree row's HasChildren change could not be applied (HRESULT 0x%08X); rebuilding the rows.",
                static_cast<unsigned int>(winrt::to_hresult()));
            flattener->QueueTreeRowsRebuild();
        }
        return S_OK;
    }

private:
    std::weak_ptr<TableViewRowFlattener> m_flattener;
};

// The list's ABI pointer is the cookie the framework passes back (NodeRowsHandler), so a report finds the row whose list
// it is without comparing objects.
bool TableViewRowFlattener::AddRowsHandler(NodeList const& list, EventRegistrationToken& token)
{
    if (!m_hasNodeRows || !list || token.value)
    {
        return true;
    }
    auto const rows = NodeRowsOf(list);
    if (!m_nodeRowsHandler)
    {
        m_nodeRowsHandler = winrt::make_self<NodeRowsHandler>(weak_from_this()).as<ICollectionViewNodeBatchHandler>();
    }
    if (!rows || FAILED(rows->AddHasChildrenHandler(m_nodeRowsHandler.get(), static_cast<UINT64>(reinterpret_cast<uintptr_t>(winrt::get_abi(list))), &token)))
    {
        token = {};
        return false;
    }
    return true;
}

void TableViewRowFlattener::RemoveRowsHandler(NodeList const& list, EventRegistrationToken& token) noexcept
{
    if (!list || !token.value)
    {
        return;
    }
    if (auto const rows = NodeRowsOf(list))
    {
        (void)rows->RemoveHasChildrenHandler(token);
    }
    token = {};
}

// A list that cannot report HasChildren: every row follows its node again, from a rebuild.
void TableViewRowFlattener::StopNodeRows()
{
    if (!m_hasNodeRows)
    {
        return;
    }
    TVDiag::LogRetailF(L"[TableView] A node list of the view did not take TableView's HasChildren handler; the rows follow their nodes.");
    m_hasNodeRows = false;
    QueueTreeRowsRebuild();
}
void TableViewRowFlattener::DetachTreeRows(bool isDestroying)
{
    if (!m_treeRowsAttached)
    {
        return;
    }
    m_treeRowsAttached = false;
    auto rows = std::exchange(m_nodeRows, {});
    InvalidateNodeKeyIndex();
    for (auto& row : rows)
    {
        UnsubscribeFromChildren(row);
    }
    m_indexByNodeKey.clear();
    InvalidateNodeKeyIndex();
    m_treeRowsStale = false;
    m_filterExpansion.SetAllExpanded(true);
    m_removedNodeKeys.clear();
    if (isDestroying)
    {
        return;
    }
    // A new list, not Clear(): the repeater may still show the old one until the rows change, and needs no Reset. The
    // old one, and the items it holds, go when the repeater lets go of it.
    m_treeRows.set(winrt::make<TrackedRowsVector>().as<winrt::Windows::Foundation::Collections::IObservableVector<winrt::IInspectable>>());
    m_treeRowsView.set(winrt::ItemsSourceView{ m_treeRows.get() });
}

bool TableViewRowFlattener::EffectiveExpanded(winrt::hstring const& nodeKey, bool hasChildren, bool isContext) const
{
    if (!hasChildren)
    {
        return false;
    }
    const bool isStale = IsStaleAddressKey(nodeKey);
    if (isContext)
    {
        return isStale ? m_filterExpansion.IsExpandedByDefault() : m_filterExpansion.IsExpanded(nodeKey);
    }
    return isStale ? m_nodeExpansion.IsExpandedByDefault() : m_nodeExpansion.IsExpanded(nodeKey);
}

bool TableViewRowFlattener::IsAddressKey(winrt::hstring const& nodeKey)
{
    const std::wstring_view view{ nodeKey.c_str(), nodeKey.size() };
    return view.size() > c_nodeKeyPrefix.size() && view.starts_with(c_nodeKeyPrefix) &&
        (view[c_nodeKeyPrefix.size()] == L'o' || view[c_nodeKeyPrefix.size()] == L'i');
}

// The object an address key names: the node's Key when it has one, else its item (ComposeNodeKey).
winrt::IInspectable TableViewRowFlattener::AddressKeyOwner(ViewNode const& node)
{
    auto key = node.Key();
    return key ? key : node.Item();
}

winrt::IInspectable TableViewRowFlattener::AddressKeyOwner(NodeRow const& row) const
{
    if (!IsAddressKey(row.NodeKey))
    {
        return nullptr;
    }
    if (row.NodeKey.c_str()[c_nodeKeyPrefix.size()] == L'i')
    {
        return row.Item.get();
    }
    return row.Node ? row.Node.get().Key() : nullptr;
}

void TableViewRowFlattener::RememberAddressKeyOwner(winrt::hstring const& nodeKey, winrt::IInspectable const& owner)
{
    if (!owner || !IsAddressKey(nodeKey))
    {
        return;
    }
    try
    {
        m_addressKeyOwners[nodeKey] = winrt::make_weak(owner);
    }
    catch (...)
    {
        // An object without weak references cannot be checked: its intent is kept, as for a value key.
        m_addressKeyOwners.erase(nodeKey);
    }
}

bool TableViewRowFlattener::IsStaleAddressKey(winrt::hstring const& nodeKey) const
{
    if (m_addressKeyOwners.empty())
    {
        return false;
    }
    auto const found = m_addressKeyOwners.find(nodeKey);
    return found != m_addressKeyOwners.end() && !found->second.get();
}

void TableViewRowFlattener::PruneStaleAddressKeys()
{
    for (auto entry = m_addressKeyOwners.begin(); entry != m_addressKeyOwners.end();)
    {
        if (entry->second.get())
        {
            ++entry;
            continue;
        }
        m_nodeExpansion.Forget(entry->first);
        m_filterExpansion.Forget(entry->first);
        entry = m_addressKeyOwners.erase(entry);
    }
}

TableViewRowFlattener::NodeRow TableViewRowFlattener::MakeNodeRow(
    ViewNode const& node,
    winrt::hstring const& parentKey,
    int32_t depth,
    int32_t siblingIndex,
    int32_t siblingCount)
{
    NodeRow row{ m_trackerOwner };
    row.Node.set(node);
    row.Item.set(node.Item());
    row.NodeKey = NodeKeyFor(node);
    row.NodeKeyHash = HashNodeKey(row.NodeKey);
    row.ParentKey = parentKey;
    row.Depth = depth;
    row.SiblingIndex = siblingIndex;
    row.SiblingCount = siblingCount;
    // HasChildren, not Children.Size: a collapsed row makes no Children list.
    row.HasChildren = node.HasChildren();
    row.IsFilterContext = node.IsFilterContext();
    row.IsExpanded = EffectiveExpanded(row.NodeKey, row.HasChildren, row.IsFilterContext);
    if (row.IsExpanded)
    {
        row.Children.set(node.Children());
    }
    return row;
}

TableViewRowFlattener::NodeRow TableViewRowFlattener::MakeNodeRow(
    NodeList const& list,
    uint32_t index,
    CollectionViewNodeInfo& data,
    winrt::hstring const& parentKey,
    int32_t depth,
    int32_t siblingCount)
{
    auto const release = wil::scope_exit([&data]() noexcept { ReleaseRow(data); });
    NodeRow row{ m_trackerOwner };
    row.Item.set(winrt::IInspectable{ std::exchange(data.Item, nullptr), winrt::take_ownership_from_abi });
    row.NodeKey = NodeKeyFor(data, row.Item.get());
    row.NodeKeyHash = HashNodeKey(row.NodeKey);
    row.ParentKey = parentKey;
    row.Depth = depth;
    row.SiblingIndex = static_cast<int32_t>(index) + 1;
    row.SiblingCount = siblingCount;
    row.HasChildren = data.HasChildren != FALSE;
    row.IsFilterContext = data.IsFilterContext != FALSE;
    row.IsExpanded = EffectiveExpanded(row.NodeKey, row.HasChildren, row.IsFilterContext);
    // A leaf needs no node object; one keyed by its item keeps it, so a Replace (a new item, so a new key) finds the row.
    if (row.HasChildren || IsItemKey(row.NodeKey))
    {
        row.Node.set(list.GetAt(index).as<ViewNode>());
    }
    if (row.IsExpanded)
    {
        row.Children.set(row.Node.get().Children());
    }
    return row;
}

void TableViewRowFlattener::EmitNodeRows(
    NodeList const& list,
    uint32_t begin,
    uint32_t end,
    winrt::hstring const& parentKey,
    int32_t depth,
    std::vector<winrt::IInspectable>& items,
    std::vector<NodeRow>& rows)
{
    struct Frame
    {
        NodeList List{ nullptr };
        uint32_t Next{ 0 };
        uint32_t End{ 0 };
        int32_t Count{ 0 };
        winrt::hstring ParentKey;
        int32_t Depth{ 0 };
        winrt::com_ptr<ICollectionViewNodeBatch> Rows{ nullptr };
        NodeRowBuffer Buffer{};
    };

    auto const rowsOf = [this](NodeList const& nodes) -> winrt::com_ptr<ICollectionViewNodeBatch>
    {
        return m_hasNodeRows ? NodeRowsOf(nodes) : nullptr;
    };

    std::vector<Frame> stack;
    stack.push_back({ list, begin, end, static_cast<int32_t>(list.Size()), parentKey, depth, rowsOf(list) });
    while (!stack.empty())
    {
        auto& frame = stack.back();
        if (frame.Next >= frame.End)
        {
            stack.pop_back();
            continue;
        }

        const uint32_t index = frame.Next++;
        NodeRow row{ m_trackerOwner };
        if (frame.Rows)
        {
            row = MakeNodeRow(frame.List, index, frame.Buffer.Take(frame.Rows.get(), index, frame.End), frame.ParentKey, frame.Depth, frame.Count);
        }
        else
        {
            auto const node = frame.List.GetAt(index).try_as<ViewNode>();
            if (!node)
            {
                continue;
            }
            row = MakeNodeRow(node, frame.ParentKey, frame.Depth, static_cast<int32_t>(index) + 1, frame.Count);
        }

        const int32_t childDepth = frame.Depth + 1;
        auto const children = row.IsExpanded ? row.Children.get() : nullptr;
        auto const key = row.NodeKey;
        items.push_back(row.Item.get());
        rows.push_back(std::move(row));
        // May grow the stack: frame is not used after this.
        if (children)
        {
            const uint32_t count = children.Size();
            stack.push_back({ children, 0, count, static_cast<int32_t>(count), key, childDepth, rowsOf(children) });
        }
    }
}

void TableViewRowFlattener::RebuildTreeRows()
{
    AssertOnUiThread();

    if (m_treeRowsInFlight)
    {
        m_treeRowsPending = true;
        return;
    }

    auto const keepAlive = shared_from_this();
    m_treeRowsStale = false;
    PruneStaleAddressKeys();
    int passes = 0;
    do
    {
        if (passes++ == c_maxTreeRebuildPasses)
        {
            // A handler that changes the tree on every rebuild would keep the UI thread here; the rest waits a turn.
            TVDiag::LogRetailF(L"[TableView] The view's tree changed during each of %d consecutive row rebuilds; rebuilding again on the next turn.",
                c_maxTreeRebuildPasses);
            m_treeRowsPending = false;
            QueueTreeRowsRebuild();
            break;
        }

        m_treeRowsInFlight = true;
        m_treeRowsPending = false;
        auto const done = wil::scope_exit([this]() noexcept { m_treeRowsInFlight = false; });
        if (std::exchange(m_treeRootsResetPending, false))
        {
            m_filterExpansion.SetAllExpanded(true);
        }

        std::vector<winrt::IInspectable> items;
        std::vector<NodeRow> rows;
        bool isComplete = true;
        if (auto const nodes = m_viewNodes.get())
        {
            try
            {
                EmitNodeRows(nodes, 0, nodes.Size(), {}, 0, items, rows);
            }
            catch (...)
            {
                TVDiag::LogRetailF(L"[TableView] The view's nodes could not be read (HRESULT 0x%08X).",
                    static_cast<unsigned int>(winrt::to_hresult()));
                items.clear();
                rows.clear();
                // A transient failure (an app getter) keeps the rows shown and tries again on the next turn; one that
                // persists shows the tree empty, as before the rows could be read.
                if (m_treeRebuildFailures < c_maxTreeRebuildPasses)
                {
                    ++m_treeRebuildFailures;
                    m_treeRowsPending = false;
                    QueueTreeRowsRebuild();
                    break;
                }
                isComplete = false;
            }
        }
        isComplete = ApplyTreeRows(std::move(items), std::move(rows)) && isComplete;
        if (isComplete)
        {
            m_treeRebuildFailures = 0;
        }
        else if (m_treeRebuildFailures < c_maxTreeRebuildPasses)
        {
            // A row the app's node or list would not let follow: the rows are shown, and rebuilt on the next turn.
            ++m_treeRebuildFailures;
            QueueTreeRowsRebuild();
        }
    } while (m_treeRowsPending);

    RunPendingAttachViewGroups();
}

void TableViewRowFlattener::QueueTreeRowsRebuild()
{
    m_treeRowsStale = true;
    if (m_treeRebuildQueued)
    {
        return;
    }
    auto const queue = winrt::Microsoft::UI::Dispatching::DispatcherQueue::GetForCurrentThread();
    std::weak_ptr<TableViewRowFlattener> weakThis = weak_from_this();
    m_treeRebuildQueued = queue && queue.TryEnqueue([weakThis]()
    {
        winrt::IInspectable owner{ nullptr };
        if (auto const strongThis = weakThis.lock(); strongThis && (owner = strongThis->m_pinOwner()))
        {
            strongThis->m_treeRebuildQueued = false;
            if (strongThis->m_treeRowsAttached && strongThis->m_treeRowsStale)
            {
                strongThis->RebuildTreeRows();
            }
        }
    });
}

bool TableViewRowFlattener::ApplyTreeRows(std::vector<winrt::IInspectable>&& items, std::vector<NodeRow>&& rows)
{
    auto previous = std::exchange(m_nodeRows, std::move(rows));
    // App code below (a node's Children, a revoke) may look rows up.
    InvalidateNodeKeyIndex();

    // A row whose node and Children list stay keeps its subscriptions, so a rebuild does not resubscribe every row.
    bool isComplete = true;
    std::unordered_map<void*, NodeRow*> kept;
    kept.reserve(previous.size());
    for (auto& row : previous)
    {
        if (row.Node)
        {
            kept.emplace(winrt::get_abi(row.Node.get()), &row);
        }
    }
    for (auto& row : m_nodeRows)
    {
        auto const found = row.Node ? kept.find(winrt::get_abi(row.Node.get())) : kept.end();
        if (found != kept.end())
        {
            auto& old = *found->second;
            // Only into an empty slot: a token the new row already holds is not overwritten, and the old one goes with
            // the old row (UnsubscribeFromChildren below).
            if (!row.NodeToken.value)
            {
                row.NodeToken = std::exchange(old.NodeToken, {});
            }
            if (winrt::get_abi(row.Children.get()) == winrt::get_abi(old.Children.get()))
            {
                if (!row.ChildrenToken.value)
                {
                    row.ChildrenToken = std::exchange(old.ChildrenToken, {});
                }
                if (!row.RowsToken.value)
                {
                    row.RowsToken = std::exchange(old.RowsToken, {});
                }
            }
            kept.erase(found);
        }
        // App code (an app node's Children, an add accessor): a row that throws is shown without following its node,
        // and the swap below still runs, so m_nodeRows never describes other rows than m_treeRows.
        try
        {
            SubscribeToNode(row);
            SubscribeToChildren(row);
        }
        catch (...)
        {
            TVDiag::LogRetailF(L"[TableView] A tree row's node could not be followed (HRESULT 0x%08X).",
                static_cast<unsigned int>(winrt::to_hresult()));
            isComplete = false;
        }
    }
    for (auto& row : previous)
    {
        UnsubscribeFromChildren(row);
    }
    InvalidateNodeKeyIndex();
    m_treeRows.get().ReplaceAll(items);
    return isComplete;
}

void TableViewRowFlattener::SubscribeToNode(NodeRow& row)
{
    if (row.NodeToken.value || !row.Node)
    {
        return;
    }
    auto const notify = row.Node.get().try_as<winrt::Microsoft::UI::Xaml::Data::INotifyPropertyChanged>();
    if (!notify)
    {
        // The framework view's rows follow HasChildren through their lists (ICollectionViewNodeBatch).
        if (m_hasNodeRows)
        {
            return;
        }
        // An app's node that does not raise HasChildren: its Children list says when the chevron changes.
        if (!row.Children)
        {
            row.Children.set(row.Node.get().Children());
        }
        SubscribeToChildren(row);
        return;
    }

    if (!m_nodePropertyChangedHandler)
    {
        std::weak_ptr<TableViewRowFlattener> weakThis = weak_from_this();
        m_nodePropertyChangedHandler = [weakThis](winrt::IInspectable const& sender, winrt::Microsoft::UI::Xaml::Data::PropertyChangedEventArgs const& args)
        {
            winrt::IInspectable owner{ nullptr };
            auto const strongThis = weakThis.lock();
            if (!strongThis)
            {
                return;
            }
            // A framework view's lists report HasChildren (OnNodeRowHasChildrenChanged); its node reports only
            // IsFilterContext here, which no list does. An empty name is every property.
            auto const name = args.PropertyName();
            const bool isFollowed = name.empty() || name == L"IsFilterContext" || (name == L"HasChildren" && !strongThis->m_hasNodeRows);
            if (isFollowed && (owner = strongThis->m_pinOwner()))
            {
                strongThis->OnNodeStateChanged(sender.try_as<ViewNode>());
            }
        };
    }
    row.NodeToken = notify.PropertyChanged(m_nodePropertyChangedHandler);
}

void TableViewRowFlattener::SubscribeToChildren(NodeRow& row)
{
    if (!row.Children)
    {
        return;
    }
    if (!AddRowsHandler(row.Children.get(), row.RowsToken))
    {
        StopNodeRows();
    }
    if (row.ChildrenToken.value)
    {
        return;
    }

    // The row is found by its list when the list changes, so a key the row takes later (a keyless node's new item) is
    // the one its child rows get.
    std::weak_ptr<TableViewRowFlattener> weakThis = weak_from_this();
    row.ChildrenToken = row.Children.get().VectorChanged(
        [weakThis](NodeList const& sender, winrt::Windows::Foundation::Collections::IVectorChangedEventArgs const& args)
        {
            winrt::IInspectable owner{ nullptr };
            if (auto strongThis = weakThis.lock(); strongThis && (owner = strongThis->m_pinOwner()))
            {
                strongThis->OnNodeListChanged(false /* isRoots */, sender, args);
            }
        });
}

// safe_get: this also runs while the owner releases its tracker references (DetachTreeRows from the destructor).
void TableViewRowFlattener::UnsubscribeFromChildren(NodeRow& row)
{
    auto const children = row.Children.safe_get();
    RemoveRowsHandler(children, row.RowsToken);
    if (children && row.ChildrenToken.value)
    {
        auto const token = std::exchange(row.ChildrenToken, {});
        ShapingHelpers::SafeRevokeWith([&] { children.VectorChanged(token); });
    }
    row.ChildrenToken = {};
    if (row.Node && row.NodeToken.value)
    {
        auto const token = std::exchange(row.NodeToken, {});
        if (auto const notify = row.Node.safe_get().try_as<winrt::Microsoft::UI::Xaml::Data::INotifyPropertyChanged>())
        {
            ShapingHelpers::SafeRevokeWith([&] { notify.PropertyChanged(token); });
        }
    }
}

// A collapsed row learns from its node, not from a Children list, that its chevron must appear or go; one meant to be
// expanded is expanded when its first child arrives. A row the filter now keeps only for its descendants is expanded, and
// one that matches again follows its intent, as a rebuild would show them (a framework node reports IsFilterContext only
// here: a same-key Replace that changes whether the item matches moves no node).
void TableViewRowFlattener::OnNodeStateChanged(ViewNode const& node)
{
    AssertOnUiThread();
    int32_t row = -1;
    if (!node || !m_treeRowsAttached || m_treeRowsStale || !TryGetIndexForNode(node, row))
    {
        return;
    }
    if (m_treeRowsInFlight)
    {
        m_treeRowsPending = true;
        return;
    }

    auto const keepAlive = shared_from_this();
    bool hasChildren = false;
    bool isFilterContext = false;
    {
        // App code: a getter that changes the tree (clears the roots) waits for the rebuild below, so the rows do not move
        // under the index found above.
        m_treeRowsInFlight = true;
        m_treeRowsPending = false;
        auto const done = wil::scope_exit([this]() noexcept { m_treeRowsInFlight = false; });
        try
        {
            hasChildren = node.HasChildren();
            isFilterContext = node.IsFilterContext();
        }
        catch (...)
        {
            m_treeRowsPending = true;
        }
    }
    if (m_treeRowsPending)
    {
        RebuildTreeRows();
        return;
    }
    ApplyNodeState(row, hasChildren, isFilterContext);
}

// The framework view's report, through the list the node is in (cookie: the list's ABI pointer, AddRowsHandler). The row
// is found by the node's key and checked against the list and position, so a leaf row needs no node object; rows that
// do not match the list are rebuilt.
void TableViewRowFlattener::OnNodeRowHasChildrenChanged(uint64_t cookie, uint32_t index)
{
    AssertOnUiThread();
    if (!m_treeRowsAttached || m_treeRowsStale || !m_hasNodeRows)
    {
        return;
    }
    if (m_treeRowsInFlight)
    {
        m_treeRowsPending = true;
        return;
    }

    void* const listAbi = reinterpret_cast<void*>(static_cast<uintptr_t>(cookie));
    int32_t parentRow = -1;
    NodeList list = m_viewNodes.get();
    if (listAbi != winrt::get_abi(m_viewNodes.get()))
    {
        if (!TryGetIndexForChildren(listAbi, parentRow) || !m_nodeRows[parentRow].IsExpanded)
        {
            // Not a list a shown row expands: nothing shown changed.
            return;
        }
        list = m_nodeRows[parentRow].Children.get();
    }

    CollectionViewNodeInfo data{};
    auto const release = wil::scope_exit([&data]() noexcept { ReleaseRow(data); });
    auto const rows = NodeRowsOf(list);
    winrt::check_hresult(rows ? rows->GetNodeInfos(index, 1, &data) : E_NOINTERFACE);
    winrt::IInspectable item;
    winrt::copy_from_abi(item, data.Item);

    int32_t row = -1;
    const int32_t depth = (parentRow < 0) ? 0 : m_nodeRows[parentRow].Depth + 1;
    auto const key = NodeKeyFor(data, item);
    auto const isNodeRow = [&](int32_t candidate)
    {
        return m_nodeRows[candidate].Depth == depth &&
            m_nodeRows[candidate].SiblingIndex == static_cast<int32_t>(index) + 1 &&
            (parentRow < 0 || m_nodeRows[candidate].ParentKey == m_nodeRows[parentRow].NodeKey);
    };
    if (!TryGetIndexForNodeKey(key, row) || !isNodeRow(row))
    {
        // An item that is in the tree twice keys both rows alike (by the item): its row by position among its siblings.
        row = FindSiblingRow(parentRow, static_cast<int32_t>(index));
        if (row < 0 || !isNodeRow(row) || m_nodeRows[row].NodeKey != key)
        {
            // The rows do not match the list: one rebuild once the change ends.
            QueueTreeRowsRebuild();
            return;
        }
    }

    const bool hasChildren = data.HasChildren != FALSE;
    auto& nodeRow = m_nodeRows[row];
    if (hasChildren && !nodeRow.Node)
    {
        nodeRow.Node.set(list.GetAt(index).as<ViewNode>());
        InvalidateNodeKeyIndex();
        SubscribeToNode(nodeRow);
    }
    ApplyNodeState(row, hasChildren, data.IsFilterContext != FALSE);
}
void TableViewRowFlattener::ApplyNodeState(int32_t row, bool hasChildren, bool isFilterContext)
{
    auto const keepAlive = shared_from_this();
    bool applied = true;
    {
        m_treeRowsInFlight = true;
        auto const done = wil::scope_exit([this]() noexcept { m_treeRowsInFlight = false; });
        try
        {
            auto& nodeRow = m_nodeRows[row];
            nodeRow.HasChildren = hasChildren;
            nodeRow.IsFilterContext = isFilterContext;
            auto const key = nodeRow.NodeKey;
            if (nodeRow.IsExpanded != EffectiveExpanded(key, nodeRow.HasChildren, nodeRow.IsFilterContext))
            {
                applied = TryApplyNodeExpansionSplice(key);
            }
            RaiseRowMetadataChanged();
        }
        catch (...)
        {
            applied = false;
        }
    }

    if (!applied || m_treeRowsPending)
    {
        RebuildTreeRows();
    }
}

void TableViewRowFlattener::InvalidateNodeKeyIndex() noexcept
{
    m_indexByNodeKeyValid = false;
    m_indexScannedRows = 0;
}

// Building the indexes costs far more per row than comparing one, so after a change the rows are scanned until the
// scans have read a few times every row, and only then indexed.
bool TableViewRowFlattener::UseNodeKeyIndex() const
{
    if (m_indexByNodeKeyValid)
    {
        return true;
    }
    if (m_indexScannedRows < c_indexScanPasses * m_nodeRows.size())
    {
        return false;
    }
    EnsureNodeKeyIndex();
    return true;
}

template <typename Predicate>
int32_t TableViewRowFlattener::ScanRows(Predicate const& isMatch) const
{
    auto const found = std::find_if(m_nodeRows.begin(), m_nodeRows.end(), isMatch);
    m_indexScannedRows += static_cast<size_t>(found - m_nodeRows.begin()) + 1;
    return (found == m_nodeRows.end()) ? -1 : static_cast<int32_t>(found - m_nodeRows.begin());
}

void TableViewRowFlattener::EnsureNodeKeyIndex() const
{
    if (m_indexByNodeKeyValid)
    {
        return;
    }
    m_indexByNodeKey.clear();
    m_indexByNodeKey.reserve(m_nodeRows.size());
    m_indexByNode.clear();
    m_indexByNode.reserve(m_nodeRows.size());
    m_indexByChildren.clear();
    for (int32_t i = 0; i < static_cast<int32_t>(m_nodeRows.size()); ++i)
    {
        m_indexByNodeKey.emplace(m_nodeRows[i].NodeKey, i);
        if (m_nodeRows[i].Node)
        {
            m_indexByNode.emplace(winrt::get_abi(m_nodeRows[i].Node.get()), i);
        }
        if (m_nodeRows[i].Children)
        {
            m_indexByChildren.emplace(winrt::get_abi(m_nodeRows[i].Children.get()), i);
        }
    }
    m_indexByNodeKeyValid = true;
}

// By the list's ABI pointer: a framework node list answers the IObservableVector query with one pointer, so equal lists
// compare equal without another query.
int32_t TableViewRowFlattener::FindSiblingRow(int32_t parentRow, int32_t siblingIndex) const
{
    const int32_t end = (parentRow < 0) ? static_cast<int32_t>(m_nodeRows.size()) : SubtreeEnd(parentRow);
    int32_t row = parentRow + 1;
    for (int32_t i = 0; i < siblingIndex && row < end; ++i)
    {
        row = SubtreeEnd(row);
    }
    return (row < end) ? row : -1;
}

bool TableViewRowFlattener::TryGetIndexForChildren(void* listAbi, int32_t& index) const
{
    index = -1;
    if (m_kind != Kind::Tree || !listAbi)
    {
        return false;
    }
    if (!UseNodeKeyIndex())
    {
        index = ScanRows([listAbi](NodeRow const& row) { return winrt::get_abi(row.Children.get()) == listAbi; });
        return index >= 0;
    }
    auto const found = m_indexByChildren.find(listAbi);
    if (found == m_indexByChildren.end())
    {
        return false;
    }
    index = found->second;
    return true;
}

bool TableViewRowFlattener::TryGetIndexForNode(ViewNode const& node, int32_t& index) const
{
    index = -1;
    if (m_kind != Kind::Tree || !node)
    {
        return false;
    }
    void* const abi = winrt::get_abi(node);
    if (!UseNodeKeyIndex())
    {
        // The first match, as the index keeps the first.
        index = ScanRows([abi](NodeRow const& row) { return winrt::get_abi(row.Node.get()) == abi; });
        return index >= 0;
    }
    auto const found = m_indexByNode.find(abi);
    if (found == m_indexByNode.end())
    {
        return false;
    }
    index = found->second;
    return true;
}

TableViewRowFlattener::NodeRow const* TableViewRowFlattener::TryGetNodeRow(int32_t index) const
{
    if (m_kind != Kind::Tree || index < 0 || index >= static_cast<int32_t>(m_nodeRows.size()))
    {
        return nullptr;
    }
    return &m_nodeRows[index];
}

bool TableViewRowFlattener::TryGetIndexForNodeKey(winrt::hstring const& nodeKey, int32_t& index) const
{
    index = -1;
    if (m_kind != Kind::Tree)
    {
        return false;
    }
    if (!UseNodeKeyIndex())
    {
        const size_t hash = HashNodeKey(nodeKey);
        index = ScanRows([&nodeKey, hash](NodeRow const& row) { return row.NodeKeyHash == hash && row.NodeKey == nodeKey; });
        return index >= 0;
    }
    auto const found = m_indexByNodeKey.find(nodeKey);
    if (found == m_indexByNodeKey.end())
    {
        return false;
    }
    index = found->second;
    return true;
}

int32_t TableViewRowFlattener::SubtreeEnd(int32_t row) const
{
    const int32_t size = static_cast<int32_t>(m_nodeRows.size());
    const int32_t depth = m_nodeRows[row].Depth;
    int32_t end = row + 1;
    while (end < size && m_nodeRows[end].Depth > depth)
    {
        ++end;
    }
    return end;
}

void TableViewRowFlattener::RenumberSiblingRows(int32_t parentRow)
{
    const int32_t size = static_cast<int32_t>(m_nodeRows.size());
    const int32_t depth = (parentRow < 0) ? 0 : m_nodeRows[parentRow].Depth + 1;
    std::vector<int32_t> siblings;
    for (int32_t row = parentRow + 1; row < size && m_nodeRows[row].Depth == depth; row = SubtreeEnd(row))
    {
        siblings.push_back(row);
    }

    const int32_t count = static_cast<int32_t>(siblings.size());
    for (int32_t i = 0; i < count; ++i)
    {
        m_nodeRows[siblings[i]].SiblingIndex = i + 1;
        m_nodeRows[siblings[i]].SiblingCount = count;
    }

    if (parentRow >= 0)
    {
        auto& parent = m_nodeRows[parentRow];
        parent.HasChildren = count > 0;
        if (parent.IsExpanded && !parent.HasChildren)
        {
            // Its last child left: a leaf follows no Children list.
            parent.IsExpanded = false;
            UnsubscribeFromChildren(parent);
            parent.Children.set(nullptr);
            InvalidateNodeKeyIndex();
            SubscribeToNode(parent);
        }
    }
}

void TableViewRowFlattener::InsertTreeRows(int32_t index, std::vector<winrt::IInspectable> const& items, std::vector<NodeRow>&& rows)
{
    InvalidateNodeKeyIndex();
    // Each row is subscribed once it is in m_nodeRows, so a throw leaves no subscription that no row owns.
    if (static_cast<int32_t>(rows.size()) > c_maxSpliceRows)
    {
        m_nodeRows.insert(m_nodeRows.begin() + index, std::make_move_iterator(rows.begin()), std::make_move_iterator(rows.end()));
        for (size_t i = 0; i < rows.size(); ++i)
        {
            SubscribeToNode(m_nodeRows[index + i]);
            SubscribeToChildren(m_nodeRows[index + i]);
        }
        PublishTreeRows();
        return;
    }
    for (size_t i = 0; i < rows.size(); ++i)
    {
        m_nodeRows.insert(m_nodeRows.begin() + index + i, std::move(rows[i]));
        // App code: a row that cannot follow its node is still inserted, so m_nodeRows and m_treeRows stay in step, and
        // the rows are rebuilt on the next turn.
        try
        {
            SubscribeToNode(m_nodeRows[index + i]);
            SubscribeToChildren(m_nodeRows[index + i]);
        }
        catch (...)
        {
            QueueTreeRowsRebuild();
        }
        m_treeRows.get().InsertAt(static_cast<uint32_t>(index + i), items[i]);
    }
}

void TableViewRowFlattener::RemoveTreeRows(int32_t index, int32_t count)
{
    InvalidateNodeKeyIndex();
    if (count > c_maxSpliceRows)
    {
        auto const begin = m_nodeRows.begin() + index;
        std::vector<NodeRow> removed(std::make_move_iterator(begin), std::make_move_iterator(begin + count));
        m_nodeRows.erase(begin, begin + count);
        for (auto& row : removed)
        {
            UnsubscribeFromChildren(row);
        }
        PublishTreeRows();
        return;
    }
    for (int32_t i = 0; i < count; ++i)
    {
        UnsubscribeFromChildren(m_nodeRows[index]);
        m_nodeRows.erase(m_nodeRows.begin() + index);
        m_treeRows.get().RemoveAt(static_cast<uint32_t>(index));
    }
}

// A long splice is published as one Reset of every row.
void TableViewRowFlattener::PublishTreeRows()
{
    std::vector<winrt::IInspectable> items;
    items.reserve(m_nodeRows.size());
    for (auto const& row : m_nodeRows)
    {
        items.push_back(row.Item.get());
    }
    m_treeRows.get().ReplaceAll(items);
}

void TableViewRowFlattener::RaiseRowMetadataChanged() const
{
    if (auto const handler = m_rowMetadataChanged)
    {
        handler();
    }
}

void TableViewRowFlattener::OnNodeListChanged(
    bool isRoots,
    NodeList const& list,
    winrt::Windows::Foundation::Collections::IVectorChangedEventArgs const& args)
{
    AssertOnUiThread();
    if (!m_treeRowsAttached)
    {
        return;
    }

    const auto change = args.CollectionChange();
    const bool isRootsReset = isRoots && change == winrt::Windows::Foundation::Collections::CollectionChange::Reset;
    if (m_treeRowsInFlight)
    {
        // A recompute during a rebuild or splice: the rebuild it waits for starts context rows expanded again too.
        m_treeRootsResetPending = m_treeRootsResetPending || isRootsReset;
        m_treeRowsPending = true;
        return;
    }

    if (m_treeRowsStale && !isRootsReset)
    {
        // Rebuilt once the change ends (OnViewItemsChanged), not per node list it touches.
        return;
    }

    auto const keepAlive = shared_from_this();
    bool applied = false;
    {
        m_treeRowsInFlight = true;
        m_treeRowsPending = false;
        auto const done = wil::scope_exit([this]() noexcept { m_treeRowsInFlight = false; });
        try
        {
            applied = !isRootsReset && TryApplyNodeListChange(isRoots, list, change, args.Index());
        }
        catch (...)
        {
            applied = false;
        }
    }

    if (isRootsReset)
    {
        // The view recomputed (a new filter, sort or Refresh): context rows start expanded again.
        m_filterExpansion.SetAllExpanded(true);
        RebuildTreeRows();
    }
    else if (!applied)
    {
        // A long splice: one rebuild when the view's flat list reports the change (a move is a remove and an insert).
        QueueTreeRowsRebuild();
    }
    else if (m_treeRowsPending)
    {
        RebuildTreeRows();
    }
    else
    {
        RunPendingAttachViewGroups();
    }
}

bool TableViewRowFlattener::TryApplyNodeListChange(
    bool isRoots,
    NodeList const& list,
    winrt::Windows::Foundation::Collections::CollectionChange change,
    uint32_t index)
{
    using winrt::Windows::Foundation::Collections::CollectionChange;

    int32_t parentRow = -1;
    winrt::hstring parentKey;
    if (!isRoots)
    {
        // By the list, not the key: a stale list (its row left) matches nothing. A framework list raises VectorChanged
        // with the pointer its node hands out; an app's list may not, so it is compared by identity.
        if (!TryGetIndexForChildren(winrt::get_abi(list), parentRow) &&
            (m_viewNodeRows || (parentRow = ScanRows([&list](NodeRow const& row) { return row.Children && row.Children == list; })) < 0))
        {
            return true;
        }
        parentKey = m_nodeRows[parentRow].NodeKey;
    }
    else if (list != m_viewNodes.get())
    {
        return true;
    }

    if (change != CollectionChange::ItemInserted && change != CollectionChange::ItemRemoved)
    {
        return false;
    }

    if (parentRow >= 0 && !m_nodeRows[parentRow].IsExpanded)
    {
        // A collapsed node's children are not rows: its chevron may appear or go, or, if it is meant to be expanded
        // and just got its first child, its children are spliced in.
        auto& parent = m_nodeRows[parentRow];
        parent.HasChildren = list.Size() > 0;
        auto const key = parent.NodeKey;
        if (EffectiveExpanded(key, parent.HasChildren, parent.IsFilterContext))
        {
            return TryApplyNodeExpansionSplice(key);
        }
        RaiseRowMetadataChanged();
        return true;
    }

    const int32_t size = static_cast<int32_t>(m_nodeRows.size());
    const int32_t depth = (parentRow < 0) ? 0 : m_nodeRows[parentRow].Depth + 1;
    int32_t row = parentRow + 1;
    for (uint32_t sibling = 0; sibling < index; ++sibling)
    {
        if (row >= size || m_nodeRows[row].Depth != depth)
        {
            return false;
        }
        row = SubtreeEnd(row);
    }

    if (change == CollectionChange::ItemInserted)
    {
        if (row < size && m_nodeRows[row].Depth > depth)
        {
            return false;
        }
        std::vector<winrt::IInspectable> items;
        std::vector<NodeRow> rows;
        EmitNodeRows(list, index, index + 1, parentKey, depth, items, rows);
        if (static_cast<int32_t>(rows.size()) > c_maxSpliceRows)
        {
            return false;
        }
        InsertTreeRows(row, items, std::move(rows));
    }
    else
    {
        if (row >= size || m_nodeRows[row].Depth != depth)
        {
            return false;
        }
        const int32_t end = SubtreeEnd(row);
        if (end - row > c_maxSpliceRows)
        {
            return false;
        }
        // The shown subtree: its rows leave with it.
        for (int32_t removed = row; removed < end; ++removed)
        {
            m_removedNodeKeys.push_back({ m_nodeRows[removed].NodeKey, m_nodeRows[removed].Node.get() });
        }
        RemoveTreeRows(row, end - row);
        QueueForgetRemovedKeys();
    }

    RenumberSiblingRows(parentRow);
    RaiseRowMetadataChanged();
    return true;
}

void TableViewRowFlattener::OnViewItemsChanged(winrt::Windows::Foundation::Collections::IVectorChangedEventArgs const& args)
{
    if (!m_treeRowsAttached)
    {
        return;
    }

    using winrt::Windows::Foundation::Collections::CollectionChange;
    if (!m_removedNodeKeys.empty() &&
        (args.CollectionChange() == CollectionChange::ItemInserted || args.CollectionChange() == CollectionChange::ItemChanged))
    {
        KeepRemovedKeyOf(args.Index());
    }

    if (m_treeRowsStale)
    {
        RebuildTreeRows();
        return;
    }

    if (args.CollectionChange() == winrt::Windows::Foundation::Collections::CollectionChange::ItemChanged)
    {
        OnViewItemChanged(args.Index());
    }
}

void TableViewRowFlattener::OnViewItemChanged(uint32_t index)
{
    if (!m_hierarchy)
    {
        return;
    }
    if (m_treeRowsInFlight)
    {
        // App code run by a rebuild or splice (a node's getter, a revoke) replaced an item: the rows being made may hold
        // the old one, and this is the only report of the new one, so the rows are rebuilt once the change ends.
        m_treeRowsPending = true;
        return;
    }

    auto const keepAlive = shared_from_this();
    bool applied = true;
    {
        m_treeRowsInFlight = true;
        auto const done = wil::scope_exit([this]() noexcept { m_treeRowsInFlight = false; });
        try
        {
            // By node, not key: a node without a key is keyed by its item, which this change replaced. A framework view's
            // leaf row holds no node; it has a key (TableViewRowFlattener::MakeNodeRow), so it is found by that.
            auto const item = m_view.get().GetAt(index);
            auto const node = m_hierarchy.get().NodeFromItem(item);
            auto const keyObject = node ? node.Key() : nullptr;
            auto const key = node ? NodeKeyOf(keyObject, item) : winrt::hstring{};
            int32_t row = -1;
            // App getters may have changed the tree. Rebuild instead of publishing their now-stale result.
            if (!m_treeRowsPending && node &&
                (TryGetIndexForNode(node, row) || TryGetIndexForNodeKey(key, row)))
            {
                auto& nodeRow = m_nodeRows[row];
                if (key != nodeRow.NodeKey)
                {
                    auto const previousKey = nodeRow.NodeKey;
                    m_nodeExpansion.SetExpandedSilently(key, m_nodeExpansion.IsExpanded(previousKey));
                    m_nodeExpansion.Forget(previousKey);
                    m_filterExpansion.SetExpandedSilently(key, m_filterExpansion.IsExpanded(previousKey));
                    m_filterExpansion.Forget(previousKey);
                    m_addressKeyOwners.erase(previousKey);
                    RememberAddressKeyOwner(key, keyObject ? keyObject : item);
                    const int32_t end = SubtreeEnd(row);
                    for (int32_t child = row + 1; child < end; ++child)
                    {
                        if (m_nodeRows[child].ParentKey == previousKey)
                        {
                            m_nodeRows[child].ParentKey = key;
                        }
                    }
                    nodeRow.NodeKey = key;
                    nodeRow.NodeKeyHash = HashNodeKey(key);
                    InvalidateNodeKeyIndex();
                }
                nodeRow.Item.set(item);
                m_treeRows.get().SetAt(static_cast<uint32_t>(row), item);
                RaiseRowMetadataChanged();
            }
        }
        catch (...)
        {
            TVDiag::LogRetailF(L"[TableView] A replaced tree row could not be read (HRESULT 0x%08X); rebuilding the rows.",
                static_cast<unsigned int>(winrt::to_hresult()));
            applied = false;
        }
    }
    if (!applied || m_treeRowsPending)
    {
        RebuildTreeRows();
    }
    else
    {
        RunPendingAttachViewGroups();
    }
}

winrt::hstring TableViewRowFlattener::TryGetIdentityForItem(winrt::IInspectable const& item) const
{
    if (m_kind != Kind::Tree || !m_hierarchy)
    {
        return {};
    }
    try
    {
        auto const node = m_hierarchy.get().NodeFromItem(item);
        return node ? NodeKeyFor(node) : winrt::hstring{};
    }
    catch (...)
    {
        return {};
    }
}

void TableViewRowFlattener::QueueForgetRemovedKeys()
{
    if (m_forgetQueued)
    {
        return;
    }
    auto const queue = winrt::Microsoft::UI::Dispatching::DispatcherQueue::GetForCurrentThread();
    std::weak_ptr<TableViewRowFlattener> weakThis = weak_from_this();
    m_forgetQueued = queue && queue.TryEnqueue([weakThis]()
    {
        winrt::IInspectable owner{ nullptr };
        if (auto const strongThis = weakThis.lock(); strongThis && (owner = strongThis->m_pinOwner()))
        {
            strongThis->m_forgetQueued = false;
            auto const removedRows = std::exchange(strongThis->m_removedNodeKeys, {});
            for (auto const& removed : removedRows)
            {
                int32_t row = -1;
                if (!strongThis->TryGetIndexForNodeKey(removed.Key, row) && !strongThis->IsNodeInView(removed.Node, removed.Key))
                {
                    strongThis->m_nodeExpansion.Forget(removed.Key);
                    strongThis->m_filterExpansion.Forget(removed.Key);
                    strongThis->m_addressKeyOwners.erase(removed.Key);
                }
            }
            strongThis->PruneStaleAddressKeys();
        }
    });
    if (!m_forgetQueued)
    {
        m_removedNodeKeys.clear();
    }
}

// An item the view adds (or replaces) with the key of a row removed this turn is that row moved, not deleted: a same-key
// reparent recreates the node, under a collapsed row it shows no row, and its intent is kept by key.
void TableViewRowFlattener::KeepRemovedKeyOf(uint32_t viewIndex)
{
    if (!m_hierarchy)
    {
        return;
    }
    try
    {
        auto const item = m_view.get().GetAt(viewIndex);
        if (auto const node = m_hierarchy.get().NodeFromItem(item))
        {
            auto const key = NodeKeyFor(node, item);
            std::erase_if(m_removedNodeKeys, [&key](RemovedNodeKey const& removed) { return removed.Key == key; });
        }
    }
    catch (...)
    {
    }
}

// A removed row's node that the view still has, under the same key, is hidden (it moved under a collapsed row), not
// deleted. A node the view let go of no longer maps its item to itself.
bool TableViewRowFlattener::IsNodeInView(ViewNode const& node, winrt::hstring const& nodeKey) const
{
    if (!node || !m_hierarchy)
    {
        return false;
    }
    try
    {
        auto const item = node.Item();
        if (auto const source = m_hierarchy.get().try_as<ICollectionViewHierarchySource>())
        {
            BOOLEAN contains = FALSE;
            winrt::check_hresult(source->ContainsItem(static_cast<::IInspectable*>(winrt::get_abi(item)), &contains));
            return contains && NodeKeyFor(node, item) == nodeKey;
        }
        auto const current = m_hierarchy.get().NodeFromItem(item);
        return current && winrt::get_abi(current) == winrt::get_abi(node) && NodeKeyFor(current, item) == nodeKey;
    }
    catch (...)
    {
        return false;
    }
}

bool TableViewRowFlattener::IsNodeExpanded(winrt::hstring const& nodeKey) const
{
    int32_t row = -1;
    if (TryGetIndexForNodeKey(nodeKey, row))
    {
        return m_nodeRows[row].IsExpanded;
    }
    return IsStaleAddressKey(nodeKey) ? m_nodeExpansion.IsExpandedByDefault() : m_nodeExpansion.IsExpanded(nodeKey);
}

void TableViewRowFlattener::SetNodeExpanded(winrt::hstring const& nodeKey, bool isExpanded, bool isFilterContext)
{
    if (!IsNodeKey(nodeKey))
    {
        return;
    }

    int32_t row = -1;
    const bool isVisible = TryGetIndexForNodeKey(nodeKey, row);
    if (IsStaleAddressKey(nodeKey))
    {
        m_nodeExpansion.Forget(nodeKey);
        m_filterExpansion.Forget(nodeKey);
        m_addressKeyOwners.erase(nodeKey);
    }
    if (isVisible)
    {
        RememberAddressKeyOwner(nodeKey, AddressKeyOwner(m_nodeRows[row]));
    }
    if (isFilterContext || (isVisible && m_nodeRows[row].IsFilterContext))
    {
        m_filterExpansion.SetExpandedSilently(nodeKey, isExpanded);
        OnNodeExpansionChanged({ { nodeKey }, false, isExpanded });
        return;
    }

    // Through the model, so a per-node toggle and ExpandAll share one path (OnNodeExpansionChanged).
    if (m_nodeExpansion.IsExpanded(nodeKey) != isExpanded)
    {
        m_nodeExpansion.SetExpanded(nodeKey, isExpanded);
    }
    else if (isVisible && m_nodeRows[row].IsExpanded != isExpanded)
    {
        OnNodeExpansionChanged({ { nodeKey }, false, isExpanded });
    }
}

void TableViewRowFlattener::ExpandAllNodes()
{
    m_filterExpansion.SetAllExpanded(true);
    m_addressKeyOwners.clear();
    {
        // The model reports the change at once; one rebuild below instead of one there and one here.
        auto const wasInFlight = std::exchange(m_treeRowsInFlight, true);
        auto const done = wil::scope_exit([this, wasInFlight]() noexcept { m_treeRowsInFlight = wasInFlight; });
        m_nodeExpansion.SetAllExpanded(true);
    }
    RebuildTreeRows();
}

void TableViewRowFlattener::CollapseAllNodes()
{
    // The model reports the change at once (a pending rebuild); the rows are then collapsed in place or rebuilt below.
    auto const wasPending = m_treeRowsPending;
    {
        auto const wasInFlight = std::exchange(m_treeRowsInFlight, true);
        auto const done = wil::scope_exit([this, wasInFlight]() noexcept { m_treeRowsInFlight = wasInFlight; });
        m_nodeExpansion.SetAllExpanded(false);
    }
    // Context rows collapse too, including those hidden under an already-collapsed ancestor.
    m_addressKeyOwners.clear();
    m_filterExpansion.SetAllExpanded(false);
    m_treeRowsPending = wasPending;
    if (!TryCollapseAllInPlace())
    {
        RebuildTreeRows();
    }
}

// Every root row stays and no other does, so the rows that follow the view need not be read from it again.
bool TableViewRowFlattener::TryCollapseAllInPlace()
{
    AssertOnUiThread();
    if (!m_treeRowsAttached || m_treeRowsStale || m_treeRowsInFlight || m_treeRowsPending)
    {
        return false;
    }

    auto const keepAlive = shared_from_this();
    {
        // App code (a revoke, an app node's Children) may change the tree: the rebuild it asks for runs below.
        m_treeRowsInFlight = true;
        auto const done = wil::scope_exit([this]() noexcept { m_treeRowsInFlight = false; });
        auto previous = std::exchange(m_nodeRows, {});
        InvalidateNodeKeyIndex();
        auto const rootCount = static_cast<size_t>(std::count_if(previous.begin(), previous.end(), [](NodeRow const& row) { return row.Depth == 0; }));
        std::vector<winrt::IInspectable> items;
        items.reserve(rootCount);
        m_nodeRows.reserve(rootCount);
        for (auto& row : previous)
        {
            if (row.Depth != 0)
            {
                UnsubscribeFromChildren(row);
                continue;
            }
            if (row.IsExpanded)
            {
                auto const children = row.Children.get();
                RemoveRowsHandler(children, row.RowsToken);
                if (row.ChildrenToken.value)
                {
                    auto const token = std::exchange(row.ChildrenToken, {});
                    ShapingHelpers::SafeRevokeWith([&] { children.VectorChanged(token); });
                }
                row.Children.set(nullptr);
                row.IsExpanded = false;
            }
            items.push_back(row.Item.get());
            m_nodeRows.push_back(std::move(row));
            // An app's node without PropertyChanged follows its Children again; if the app fails that, a rebuild below.
            try
            {
                SubscribeToNode(m_nodeRows.back());
            }
            catch (...)
            {
                m_treeRowsPending = true;
            }
        }
        InvalidateNodeKeyIndex();
        m_treeRows.get().ReplaceAll(items);
    }

    if (m_treeRowsPending)
    {
        RebuildTreeRows();
    }
    else
    {
        RunPendingAttachViewGroups();
    }
    return true;
}

void TableViewRowFlattener::ExpandSubtree(winrt::hstring const& nodeKey)
{
    int32_t row = -1;
    if (!TryGetIndexForNodeKey(nodeKey, row))
    {
        return;
    }

    {
        // One rebuild for the whole subtree: the toggles below only record intent. The walk runs app getters, so the
        // keys are collected first and recorded only once all were read: a throw records none.
        auto const wasInFlight = std::exchange(m_treeRowsInFlight, true);
        auto const done = wil::scope_exit([this, wasInFlight]() noexcept { m_treeRowsInFlight = wasInFlight; });
        std::vector<std::pair<winrt::hstring, winrt::IInspectable>> keys;
        std::vector<ViewNode> stack;
        // A row without a node object is a leaf of the framework view.
        if (auto const node = m_nodeRows[row].Node.get())
        {
            stack.push_back(node);
        }
        while (!stack.empty())
        {
            auto const node = stack.back();
            stack.pop_back();
            if (!node.HasChildren())
            {
                continue;
            }
            auto const children = node.Children();
            auto key = NodeKeyFor(node);
            auto owner = IsAddressKey(key) ? AddressKeyOwner(node) : nullptr;
            keys.emplace_back(std::move(key), std::move(owner));
            for (auto const& child : children)
            {
                if (auto const childNode = child.try_as<ViewNode>())
                {
                    stack.push_back(childNode);
                }
            }
        }
        for (auto const& [key, owner] : keys)
        {
            m_filterExpansion.SetExpandedSilently(key, true);
            RememberAddressKeyOwner(key, owner);
            m_nodeExpansion.SetExpanded(key, true);
        }
    }
    RebuildTreeRows();
}

bool TableViewRowFlattener::SetItemExpanded(winrt::IInspectable const& item, bool isExpanded)
{
    if (m_kind != Kind::Tree || !m_hierarchy)
    {
        return false;
    }

    auto const node = m_hierarchy.get().NodeFromItem(item);
    if (!node)
    {
        return false;
    }

    if (isExpanded)
    {
        // Top down, so each ancestor's row exists when it is expanded.
        std::vector<ViewNode> ancestors;
        for (auto parent = node.Parent(); parent; parent = parent.Parent())
        {
            ancestors.push_back(parent);
        }
        for (auto ancestor = ancestors.rbegin(); ancestor != ancestors.rend(); ++ancestor)
        {
            auto const key = NodeKeyFor(*ancestor);
            if (IsAddressKey(key))
            {
                RememberAddressKeyOwner(key, AddressKeyOwner(*ancestor));
            }
            SetNodeExpanded(key, true, ancestor->IsFilterContext());
        }
    }
    auto const key = NodeKeyFor(node);
    if (IsAddressKey(key))
    {
        RememberAddressKeyOwner(key, AddressKeyOwner(node));
    }
    SetNodeExpanded(key, isExpanded, node.IsFilterContext());
    return true;
}

void TableViewRowFlattener::OnNodeExpansionChanged(ShapingHelpers::RowExpansionModel::Change const& change)
{
    AssertOnUiThread();
    if (!m_treeRowsAttached)
    {
        return;
    }

    if (m_treeRowsInFlight)
    {
        m_treeRowsPending = true;
        return;
    }

    if (change.AffectsAllKeys || change.Keys.size() != 1)
    {
        RebuildTreeRows();
        return;
    }

    auto const keepAlive = shared_from_this();
    bool applied = false;
    {
        m_treeRowsInFlight = true;
        m_treeRowsPending = false;
        auto const done = wil::scope_exit([this]() noexcept { m_treeRowsInFlight = false; });
        try
        {
            applied = TryApplyNodeExpansionSplice(change.Keys.front());
        }
        catch (...)
        {
            applied = false;
        }
    }

    if (!applied || m_treeRowsPending)
    {
        RebuildTreeRows();
    }
    else
    {
        RunPendingAttachViewGroups();
    }
}

// Brings one row's shown children in line with its effective expansion; a long run is published as one Reset.
bool TableViewRowFlattener::TryApplyNodeExpansionSplice(winrt::hstring const& nodeKey)
{
    int32_t row = -1;
    if (!TryGetIndexForNodeKey(nodeKey, row))
    {
        // Not shown (under a collapsed ancestor): the intent applies when it is.
        return true;
    }

    auto& node = m_nodeRows[row];
    const bool isExpanded = EffectiveExpanded(nodeKey, node.HasChildren, node.IsFilterContext);
    if (isExpanded == node.IsExpanded)
    {
        return true;
    }

    node.IsExpanded = isExpanded;
    if (isExpanded)
    {
        if (!node.Node)
        {
            // A rebuild finds the node object.
            return false;
        }
        // Followed only while expanded.
        if (!node.Children)
        {
            node.Children.set(node.Node.get().Children());
        }
        SubscribeToChildren(node);
        auto const children = node.Children.get();
        const int32_t depth = node.Depth + 1;
        const uint32_t count = children.Size();
        std::vector<winrt::IInspectable> items;
        std::vector<NodeRow> rows;
        items.reserve(count);
        rows.reserve(count);
        EmitNodeRows(children, 0, count, nodeKey, depth, items, rows);
        InsertTreeRows(row + 1, items, std::move(rows));
    }
    else
    {
        RemoveTreeRows(row + 1, SubtreeEnd(row) - row - 1);
        auto& collapsed = m_nodeRows[row];
        auto const children = collapsed.Children.get();
        RemoveRowsHandler(children, collapsed.RowsToken);
        if (collapsed.ChildrenToken.value)
        {
            auto const token = std::exchange(collapsed.ChildrenToken, {});
            ShapingHelpers::SafeRevokeWith([&] { children.VectorChanged(token); });
        }
        collapsed.Children.set(nullptr);
        InvalidateNodeKeyIndex();
        SubscribeToNode(collapsed);
    }

    RaiseRowMetadataChanged();
    return true;
}
