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

#include <algorithm>
#include <iterator>
#include <string>

namespace
{
    using NodeList = winrt::Windows::Foundation::Collections::IObservableVector<winrt::IInspectable>;
    using ViewNode = winrt::Microsoft::UI::Xaml::Data::ICollectionViewNode;

    constexpr std::wstring_view c_nodeKeyPrefix{ L"node:" };

    winrt::com_ptr<TableViewNodeRows::IRows> NodeRowsOf(NodeList const& list)
    {
        winrt::com_ptr<TableViewNodeRows::IRows> rows;
        if (list && FAILED(winrt::get_unknown(list)->QueryInterface(__uuidof(TableViewNodeRows::IRows), rows.put_void())))
        {
            rows = nullptr;
        }
        return rows;
    }

    // Drops the references a row read in bulk holds; each field is cleared, so this can run twice.
    void ReleaseRow(TableViewNodeRows::Row& row) noexcept
    {
        if (auto const item = std::exchange(row.Item, nullptr))
        {
            item->Release();
        }
        if (auto const keyObject = std::exchange(row.KeyObject, nullptr))
        {
            keyObject->Release();
        }
        if (auto const keyText = std::exchange(row.KeyText, nullptr))
        {
            ::WindowsDeleteString(keyText);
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
        TableViewNodeRows::Row& Take(TableViewNodeRows::IRows* rows, uint32_t index, uint32_t end)
        {
            if (m_rows.empty() || index < m_first || index - m_first >= m_rows.size())
            {
                Clear();
                m_rows.resize((std::min)(c_chunk, end - index));
                winrt::check_hresult(rows->GetRows(index, static_cast<uint32_t>(m_rows.size()), m_rows.data()));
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
        std::vector<TableViewNodeRows::Row> m_rows;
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

    bool IsScalarKeyType(winrt::Windows::Foundation::PropertyType type)
    {
        using winrt::Windows::Foundation::PropertyType;
        switch (type)
        {
        case PropertyType::String:
        case PropertyType::Boolean:
        case PropertyType::Char16:
        case PropertyType::UInt8:
        case PropertyType::Int16:
        case PropertyType::UInt16:
        case PropertyType::Int32:
        case PropertyType::UInt32:
        case PropertyType::Int64:
        case PropertyType::UInt64:
        case PropertyType::Single:
        case PropertyType::Double:
        case PropertyType::DateTime:
        case PropertyType::TimeSpan:
        case PropertyType::Guid:
            return true;
        default:
            return false;
        }
    }

    // Appends "<type>:<value>" for a scalar key of a type IsScalarKeyType accepts, from the bits the view keeps for it
    // (signed integers sign-extended, Single as its float bits, a Guid in two halves).
    void AppendScalarKey(KeyText& out, winrt::Windows::Foundation::PropertyType type, uint64_t bits, uint64_t bits2, std::wstring_view text)
    {
        using winrt::Windows::Foundation::PropertyType;
        // The type is part of the key, as the view compares keys (Int32 5 and Int64 5 differ).
        AppendSigned(out, static_cast<int>(type));
        out.Append(L':');
        switch (type)
        {
        case PropertyType::String:
            out.Append(text);
            break;
        case PropertyType::Boolean:
            out.Append(bits != 0 ? L'1' : L'0');
            break;
        case PropertyType::Int16:
        case PropertyType::Int32:
        case PropertyType::Int64:
        case PropertyType::DateTime:
        case PropertyType::TimeSpan:
            AppendSigned(out, static_cast<int64_t>(bits));
            break;
        case PropertyType::Single:
        case PropertyType::Double:
        {
            // Bit-exact, as the view compares them: decimal text would merge nearby values (1e-7 and 2e-7). -0 is 0.
            double number = 0;
            if (type == PropertyType::Single)
            {
                float single = 0;
                const uint32_t singleBits = static_cast<uint32_t>(bits);
                memcpy(&single, &singleBits, sizeof(single));
                number = single;
            }
            else
            {
                memcpy(&number, &bits, sizeof(number));
            }
            number = (number == 0) ? 0 : number;
            uint64_t numberBits = 0;
            static_assert(sizeof(numberBits) == sizeof(number));
            memcpy(&numberBits, &number, sizeof(numberBits));
            wchar_t buffer[17]{};
            swprintf_s(buffer, L"%016llx", static_cast<unsigned long long>(numberBits));
            out.Append(buffer);
            break;
        }
        case PropertyType::Guid:
        {
            GUID guid{};
            memcpy(&guid, &bits, sizeof(bits));
            memcpy(reinterpret_cast<BYTE*>(&guid) + sizeof(bits), &bits2, sizeof(bits2));
            wchar_t buffer[40]{};
            if (::StringFromGUID2(guid, buffer, ARRAYSIZE(buffer)) != 0)
            {
                out.Append(buffer);
            }
            break;
        }
        default:
            AppendDecimal(out, bits, false);
            break;
        }
    }

    // The same for a boxed key; false for an object that is not such a scalar.
    bool AppendScalarKey(KeyText& out, winrt::IInspectable const& value)
    {
        using winrt::Windows::Foundation::PropertyType;
        auto const scalar = value.try_as<winrt::Windows::Foundation::IPropertyValue>();
        auto const type = scalar ? scalar.Type() : PropertyType::OtherType;
        if (!IsScalarKeyType(type))
        {
            return false;
        }

        uint64_t bits = 0;
        uint64_t bits2 = 0;
        winrt::hstring text;
        switch (type)
        {
        case PropertyType::String: text = scalar.GetString(); break;
        case PropertyType::Boolean: bits = scalar.GetBoolean() ? 1 : 0; break;
        case PropertyType::Char16: bits = static_cast<uint64_t>(scalar.GetChar16()); break;
        case PropertyType::UInt8: bits = scalar.GetUInt8(); break;
        case PropertyType::Int16: bits = static_cast<uint64_t>(static_cast<int64_t>(scalar.GetInt16())); break;
        case PropertyType::UInt16: bits = scalar.GetUInt16(); break;
        case PropertyType::Int32: bits = static_cast<uint64_t>(static_cast<int64_t>(scalar.GetInt32())); break;
        case PropertyType::UInt32: bits = scalar.GetUInt32(); break;
        case PropertyType::Int64: bits = static_cast<uint64_t>(scalar.GetInt64()); break;
        case PropertyType::UInt64: bits = scalar.GetUInt64(); break;
        case PropertyType::Single:
        {
            const float single = scalar.GetSingle();
            uint32_t singleBits = 0;
            memcpy(&singleBits, &single, sizeof(singleBits));
            bits = singleBits;
            break;
        }
        case PropertyType::Double:
        {
            const double number = scalar.GetDouble();
            memcpy(&bits, &number, sizeof(bits));
            break;
        }
        case PropertyType::DateTime: bits = static_cast<uint64_t>(scalar.GetDateTime().time_since_epoch().count()); break;
        case PropertyType::TimeSpan: bits = static_cast<uint64_t>(scalar.GetTimeSpan().count()); break;
        case PropertyType::Guid:
        {
            const GUID guid = scalar.GetGuid();
            memcpy(&bits, &guid, sizeof(bits));
            memcpy(&bits2, reinterpret_cast<const BYTE*>(&guid) + sizeof(bits), sizeof(bits2));
            break;
        }
        default:
            break;
        }
        AppendScalarKey(out, type, bits, bits2, std::wstring_view{ text.c_str(), text.size() });
        return true;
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
// addressed by its item (item: the one it holds now, when the node may not have it yet).
winrt::hstring TableViewRowFlattener::NodeKeyFor(ViewNode const& node, winrt::IInspectable const& item)
{
    auto const key = node.Key();
    KeyText text;
    text.Append(c_nodeKeyPrefix);
    if (!key)
    {
        text.Append(L'i');
        text.Append(ObjectIdentity(item ? item : node.Item()));
        return text.ToHString();
    }

    KeyText scalar;
    if (AppendScalarKey(scalar, key))
    {
        text.Append(L'v');
        text.Append(scalar.View());
    }
    else
    {
        text.Append(L'o');
        text.Append(ObjectIdentity(key));
    }
    return text.ToHString();
}

// The same key from a row read in bulk, without boxing it.
winrt::hstring TableViewRowFlattener::NodeKeyFor(TableViewNodeRows::Row const& data, winrt::IInspectable const& item)
{
    using winrt::Windows::Foundation::PropertyType;
    KeyText text;
    text.Append(c_nodeKeyPrefix);
    const auto type = static_cast<PropertyType>(data.KeyType);
    if (data.KeyObject)
    {
        winrt::IInspectable keyObject;
        winrt::copy_from_abi(keyObject, data.KeyObject);
        text.Append(L'o');
        text.Append(ObjectIdentity(keyObject));
    }
    else if (type == PropertyType::Empty || !IsScalarKeyType(type))
    {
        text.Append(L'i');
        text.Append(ObjectIdentity(item));
    }
    else
    {
        UINT32 length = 0;
        const wchar_t* const chars = ::WindowsGetStringRawBuffer(data.KeyText, &length);
        text.Append(L'v');
        AppendScalarKey(text, type, data.KeyBits, data.KeyBits2, std::wstring_view{ chars, length });
    }
    return text.ToHString();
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
        nodes = m_hierarchy.CollectionNodes();
    }
    catch (...)
    {
        TVDiag::LogRetailF(L"[TableView] The view's CollectionNodes could not be read (HRESULT 0x%08X); showing its items flat.",
            static_cast<unsigned int>(winrt::to_hresult()));
    }

    if (nodes == m_viewNodes)
    {
        return false;
    }

    if (m_viewNodes && m_viewNodesChangedToken.value)
    {
        ShapingHelpers::SafeRevokeWith([&] { m_viewNodes.VectorChanged(m_viewNodesChangedToken); });
    }
    if (m_viewItemsChangedToken.value)
    {
        ShapingHelpers::SafeRevokeWith([&] { m_view.VectorChanged(m_viewItemsChangedToken); });
    }
    RemoveRowsHandler(m_viewNodes, m_viewNodeRowsToken);
    m_viewNodesChangedToken = {};
    m_viewItemsChangedToken = {};
    m_viewNodes = nodes;
    m_hasNodeRows = static_cast<bool>(NodeRowsOf(nodes));

    if (nodes)
    {
        AddRowsHandler(nodes, m_viewNodeRowsToken);
        // Without the roots' reports the rows follow their nodes.
        m_hasNodeRows = m_hasNodeRows && m_viewNodeRowsToken.value;
        std::weak_ptr<TableViewRowFlattener> weakThis = weak_from_this();
        m_viewNodesChangedToken = nodes.VectorChanged(
            [weakThis](NodeList const& sender, winrt::Windows::Foundation::Collections::IVectorChangedEventArgs const& args)
            {
                if (auto strongThis = weakThis.lock())
                {
                    strongThis->OnNodeListChanged(true /* isRoots */, sender, args);
                }
            });

        // A Replace that keeps the item's keys keeps its node; only the flat list says which item it now holds. The flat
        // list changes after the node lists, so it also ends a change whose node lists the rows could not follow.
        m_viewItemsChangedToken = m_view.VectorChanged(
            [weakThis](auto const&, winrt::Windows::Foundation::Collections::IVectorChangedEventArgs const& args)
            {
                if (auto strongThis = weakThis.lock())
                {
                    strongThis->OnViewItemsChanged(args);
                }
            });
    }

    // Read again by the next Update.
    if (m_kind == Kind::Tree)
    {
        m_kind = Kind::None;
        m_rowMetadataStale = true;
    }
    m_filterOverlayCollapsed.clear();
    return true;
}

struct TableViewRowFlattener::NodeRowsHandler : winrt::implements<NodeRowsHandler, TableViewNodeRows::IHandler>
{
    explicit NodeRowsHandler(std::weak_ptr<TableViewRowFlattener> flattener) : m_flattener(std::move(flattener)) {}

    HRESULT STDMETHODCALLTYPE OnHasChildrenChanged(_In_ ::IUnknown* list, UINT32 index) noexcept override
    {
        try
        {
            if (auto const flattener = m_flattener.lock())
            {
                winrt::Windows::Foundation::IUnknown unknown;
                winrt::copy_from_abi(unknown, list);
                flattener->OnNodeRowHasChildrenChanged(unknown.as<NodeList>(), index);
            }
            return S_OK;
        }
        catch (...)
        {
            return winrt::to_hresult();
        }
    }

private:
    std::weak_ptr<TableViewRowFlattener> m_flattener;
};

void TableViewRowFlattener::AddRowsHandler(NodeList const& list, EventRegistrationToken& token)
{
    if (!m_hasNodeRows || !list || token.value)
    {
        return;
    }
    auto const rows = NodeRowsOf(list);
    if (!rows)
    {
        return;
    }
    if (!m_nodeRowsHandler)
    {
        auto const handler = winrt::make_self<NodeRowsHandler>(weak_from_this());
        m_nodeRowsHandler.copy_from(handler.get());
    }
    if (FAILED(rows->AddRowsHandler(m_nodeRowsHandler.get(), &token)))
    {
        token = {};
    }
}

void TableViewRowFlattener::RemoveRowsHandler(NodeList const& list, EventRegistrationToken& token)
{
    if (!list || !token.value)
    {
        return;
    }
    if (auto const rows = NodeRowsOf(list))
    {
        rows->RemoveRowsHandler(token);
    }
    token = {};
}

void TableViewRowFlattener::DetachTreeRows(bool isDestroying)
{
    if (!m_treeRowsAttached)
    {
        return;
    }
    m_treeRowsAttached = false;
    auto rows = std::exchange(m_nodeRows, {});
    for (auto& row : rows)
    {
        UnsubscribeFromChildren(row);
    }
    m_indexByNodeKey.clear();
    InvalidateNodeKeyIndex();
    m_treeRowsStale = false;
    m_filterOverlayCollapsed.clear();
    m_removedNodeKeys.clear();
    if (isDestroying)
    {
        return;
    }
    // A new list, not Clear(): the repeater may still show the old one until the rows change, and needs no Reset. The
    // old one, and the items it holds, go when the repeater lets go of it.
    m_treeRows = winrt::single_threaded_observable_vector<winrt::IInspectable>();
    m_treeRowsView = winrt::ItemsSourceView{ m_treeRows };
}

bool TableViewRowFlattener::EffectiveExpanded(winrt::hstring const& nodeKey, bool hasChildren, bool isContext) const
{
    if (!hasChildren)
    {
        return false;
    }
    if (isContext)
    {
        return !m_filterOverlayCollapsed.contains(nodeKey);
    }
    return m_nodeExpansion.IsExpanded(nodeKey);
}

TableViewRowFlattener::NodeRow TableViewRowFlattener::MakeNodeRow(
    ViewNode const& node,
    winrt::hstring const& parentKey,
    int32_t depth,
    int32_t siblingIndex,
    int32_t siblingCount)
{
    NodeRow row;
    row.Node = node;
    row.Item = node.Item();
    row.NodeKey = NodeKeyFor(node);
    row.NodeKeyHash = HashNodeKey(row.NodeKey);
    row.ParentKey = parentKey;
    row.Depth = depth;
    row.SiblingIndex = siblingIndex;
    row.SiblingCount = siblingCount;
    // HasChildren, not Children.Size: a collapsed row makes no Children list.
    row.HasChildren = node.HasChildren();
    row.IsContext = node.IsContext();
    row.IsExpanded = EffectiveExpanded(row.NodeKey, row.HasChildren, row.IsContext);
    if (row.IsExpanded)
    {
        row.Children = node.Children();
    }
    return row;
}

TableViewRowFlattener::NodeRow TableViewRowFlattener::MakeNodeRow(
    NodeList const& list,
    uint32_t index,
    TableViewNodeRows::Row& data,
    winrt::hstring const& parentKey,
    int32_t depth,
    int32_t siblingCount)
{
    auto const release = wil::scope_exit([&data]() noexcept { ReleaseRow(data); });
    NodeRow row;
    row.Item = winrt::IInspectable{ std::exchange(data.Item, nullptr), winrt::take_ownership_from_abi };
    row.NodeKey = NodeKeyFor(data, row.Item);
    row.NodeKeyHash = HashNodeKey(row.NodeKey);
    row.ParentKey = parentKey;
    row.Depth = depth;
    row.SiblingIndex = static_cast<int32_t>(index) + 1;
    row.SiblingCount = siblingCount;
    row.HasChildren = data.HasChildren != FALSE;
    row.IsContext = data.IsContext != FALSE;
    row.IsExpanded = EffectiveExpanded(row.NodeKey, row.HasChildren, row.IsContext);
    // A leaf needs no node object; a keyless one keeps it, so a Replace (a new item, so a new key) finds the row.
    if (row.HasChildren || (!data.KeyObject && data.KeyType == static_cast<INT32>(winrt::Windows::Foundation::PropertyType::Empty)))
    {
        row.Node = list.GetAt(index).as<ViewNode>();
    }
    if (row.IsExpanded)
    {
        row.Children = row.Node.Children();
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
        winrt::com_ptr<TableViewNodeRows::IRows> Rows{ nullptr };
        NodeRowBuffer Buffer{};
    };

    auto const rowsOf = [this](NodeList const& nodes) -> winrt::com_ptr<TableViewNodeRows::IRows>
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
        NodeRow row;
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
        auto const children = row.IsExpanded ? row.Children : nullptr;
        auto const key = row.NodeKey;
        items.push_back(row.Item);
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

        std::vector<winrt::IInspectable> items;
        std::vector<NodeRow> rows;
        if (auto const nodes = m_viewNodes)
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
            }
        }
        ApplyTreeRows(std::move(items), std::move(rows));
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
        if (auto const strongThis = weakThis.lock())
        {
            strongThis->m_treeRebuildQueued = false;
            if (strongThis->m_treeRowsAttached && strongThis->m_treeRowsStale)
            {
                strongThis->RebuildTreeRows();
            }
        }
    });
}

void TableViewRowFlattener::ApplyTreeRows(std::vector<winrt::IInspectable>&& items, std::vector<NodeRow>&& rows)
{
    auto previous = std::exchange(m_nodeRows, std::move(rows));

    // A row whose node and Children list stay keeps its subscriptions, so a rebuild does not resubscribe every row.
    std::unordered_map<void*, NodeRow*> kept;
    kept.reserve(previous.size());
    for (auto& row : previous)
    {
        if (row.Node)
        {
            kept.emplace(winrt::get_abi(row.Node), &row);
        }
    }
    for (auto& row : m_nodeRows)
    {
        auto const found = row.Node ? kept.find(winrt::get_abi(row.Node)) : kept.end();
        if (found != kept.end())
        {
            auto& old = *found->second;
            row.NodeToken = std::exchange(old.NodeToken, {});
            if (row.Children == old.Children)
            {
                row.ChildrenToken = std::exchange(old.ChildrenToken, {});
                row.RowsToken = std::exchange(old.RowsToken, {});
            }
            kept.erase(found);
        }
        SubscribeToNode(row);
        SubscribeToChildren(row);
    }
    for (auto& row : previous)
    {
        UnsubscribeFromChildren(row);
    }
    InvalidateNodeKeyIndex();
    m_treeRows.ReplaceAll(items);
}

void TableViewRowFlattener::SubscribeToNode(NodeRow& row)
{
    // The framework view's rows follow HasChildren through their lists (TableViewNodeRows).
    if (row.NodeToken.value || !row.Node || m_hasNodeRows)
    {
        return;
    }
    auto const notify = row.Node.try_as<winrt::Microsoft::UI::Xaml::Data::INotifyPropertyChanged>();
    if (!notify)
    {
        // An app's node that does not raise HasChildren: its Children list says when the chevron changes.
        if (!row.Children)
        {
            row.Children = row.Node.Children();
        }
        SubscribeToChildren(row);
        return;
    }

    if (!m_nodePropertyChangedHandler)
    {
        std::weak_ptr<TableViewRowFlattener> weakThis = weak_from_this();
        m_nodePropertyChangedHandler = [weakThis](winrt::IInspectable const& sender, winrt::Microsoft::UI::Xaml::Data::PropertyChangedEventArgs const& args)
        {
            if (auto strongThis = weakThis.lock(); strongThis && args.PropertyName() == L"HasChildren")
            {
                strongThis->OnNodeHasChildrenChanged(sender.try_as<ViewNode>());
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
    AddRowsHandler(row.Children, row.RowsToken);
    if (row.ChildrenToken.value)
    {
        return;
    }

    // The row is found by its list when the list changes, so a key the row takes later (a keyless node's new item) is
    // the one its child rows get.
    std::weak_ptr<TableViewRowFlattener> weakThis = weak_from_this();
    row.ChildrenToken = row.Children.VectorChanged(
        [weakThis](NodeList const& sender, winrt::Windows::Foundation::Collections::IVectorChangedEventArgs const& args)
        {
            if (auto strongThis = weakThis.lock())
            {
                strongThis->OnNodeListChanged(false /* isRoots */, sender, args);
            }
        });
}

void TableViewRowFlattener::UnsubscribeFromChildren(NodeRow& row)
{
    RemoveRowsHandler(row.Children, row.RowsToken);
    if (row.Children && row.ChildrenToken.value)
    {
        auto const children = row.Children;
        auto const token = std::exchange(row.ChildrenToken, {});
        ShapingHelpers::SafeRevokeWith([&] { children.VectorChanged(token); });
    }
    if (row.Node && row.NodeToken.value)
    {
        auto const token = std::exchange(row.NodeToken, {});
        if (auto const notify = row.Node.try_as<winrt::Microsoft::UI::Xaml::Data::INotifyPropertyChanged>())
        {
            ShapingHelpers::SafeRevokeWith([&] { notify.PropertyChanged(token); });
        }
    }
}

// A collapsed row learns from its node, not from a Children list, that its chevron must appear or go; one meant to be
// expanded is expanded when its first child arrives.
void TableViewRowFlattener::OnNodeHasChildrenChanged(ViewNode const& node)
{
    AssertOnUiThread();
    int32_t row = -1;
    if (!m_treeRowsAttached || m_treeRowsStale || !TryGetIndexForNode(node, row))
    {
        return;
    }
    if (m_treeRowsInFlight)
    {
        m_treeRowsPending = true;
        return;
    }

    bool hasChildren = false;
    try
    {
        hasChildren = node.HasChildren();
    }
    catch (...)
    {
        RebuildTreeRows();
        return;
    }
    ApplyHasChildren(row, hasChildren);
}

// The framework view's report, through the list the node is in: the row is found by the list and position, so a leaf
// row needs no node object.
void TableViewRowFlattener::OnNodeRowHasChildrenChanged(NodeList const& list, uint32_t index)
{
    AssertOnUiThread();
    if (!m_treeRowsAttached || m_treeRowsStale)
    {
        return;
    }
    if (m_treeRowsInFlight)
    {
        m_treeRowsPending = true;
        return;
    }

    int32_t parentRow = -1;
    if (list != m_viewNodes)
    {
        auto const found = std::find_if(m_nodeRows.begin(), m_nodeRows.end(), [&list](NodeRow const& row) { return row.Children == list; });
        if (found == m_nodeRows.end() || !found->IsExpanded)
        {
            return;
        }
        parentRow = static_cast<int32_t>(found - m_nodeRows.begin());
    }

    const int32_t size = static_cast<int32_t>(m_nodeRows.size());
    const int32_t depth = (parentRow < 0) ? 0 : m_nodeRows[parentRow].Depth + 1;
    int32_t row = parentRow + 1;
    for (uint32_t sibling = 0; sibling < index && row < size && m_nodeRows[row].Depth == depth; ++sibling)
    {
        row = SubtreeEnd(row);
    }
    if (row >= size || m_nodeRows[row].Depth != depth || m_nodeRows[row].SiblingIndex != static_cast<int32_t>(index) + 1)
    {
        // The rows do not match the list: one rebuild once the change ends.
        QueueTreeRowsRebuild();
        return;
    }

    bool hasChildren = false;
    try
    {
        TableViewNodeRows::Row data{};
        auto const rows = NodeRowsOf(list);
        winrt::check_hresult(rows ? rows->GetRows(index, 1, &data) : E_NOINTERFACE);
        ReleaseRow(data);
        hasChildren = data.HasChildren != FALSE;
        auto& nodeRow = m_nodeRows[row];
        if (hasChildren && !nodeRow.Node)
        {
            nodeRow.Node = list.GetAt(index).as<ViewNode>();
            InvalidateNodeKeyIndex();
        }
    }
    catch (...)
    {
        RebuildTreeRows();
        return;
    }
    ApplyHasChildren(row, hasChildren);
}

void TableViewRowFlattener::ApplyHasChildren(int32_t row, bool hasChildren)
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
            auto const key = nodeRow.NodeKey;
            if (nodeRow.IsExpanded != EffectiveExpanded(key, nodeRow.HasChildren, nodeRow.IsContext))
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
    for (int32_t i = 0; i < static_cast<int32_t>(m_nodeRows.size()); ++i)
    {
        m_indexByNodeKey.emplace(m_nodeRows[i].NodeKey, i);
        if (m_nodeRows[i].Node)
        {
            m_indexByNode.emplace(winrt::get_abi(m_nodeRows[i].Node), i);
        }
    }
    m_indexByNodeKeyValid = true;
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
        index = ScanRows([abi](NodeRow const& row) { return winrt::get_abi(row.Node) == abi; });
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
            parent.Children = nullptr;
            SubscribeToNode(parent);
        }
    }
}

void TableViewRowFlattener::InsertTreeRows(int32_t index, std::vector<winrt::IInspectable> const& items, std::vector<NodeRow>&& rows)
{
    InvalidateNodeKeyIndex();
    for (auto& row : rows)
    {
        SubscribeToNode(row);
        SubscribeToChildren(row);
    }
    if (static_cast<int32_t>(rows.size()) > c_maxSpliceRows)
    {
        m_nodeRows.insert(m_nodeRows.begin() + index, std::make_move_iterator(rows.begin()), std::make_move_iterator(rows.end()));
        PublishTreeRows();
        return;
    }
    for (size_t i = 0; i < rows.size(); ++i)
    {
        m_nodeRows.insert(m_nodeRows.begin() + index + i, std::move(rows[i]));
        m_treeRows.InsertAt(static_cast<uint32_t>(index + i), items[i]);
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
        m_treeRows.RemoveAt(static_cast<uint32_t>(index));
    }
}

// A long splice is published as one Reset of every row.
void TableViewRowFlattener::PublishTreeRows()
{
    std::vector<winrt::IInspectable> items;
    items.reserve(m_nodeRows.size());
    for (auto const& row : m_nodeRows)
    {
        items.push_back(row.Item);
    }
    m_treeRows.ReplaceAll(items);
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

    if (m_treeRowsInFlight)
    {
        m_treeRowsPending = true;
        return;
    }

    const auto change = args.CollectionChange();
    const bool isRootsReset = isRoots && change == winrt::Windows::Foundation::Collections::CollectionChange::Reset;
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
        m_filterOverlayCollapsed.clear();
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
        // By the list, not the key: cheaper than the key index, and a stale list (its row left) matches nothing.
        auto const found = std::find_if(m_nodeRows.begin(), m_nodeRows.end(), [&list](NodeRow const& row) { return row.Children == list; });
        if (found == m_nodeRows.end())
        {
            return true;
        }
        parentRow = static_cast<int32_t>(found - m_nodeRows.begin());
        parentKey = found->NodeKey;
    }
    else if (list != m_viewNodes)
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
        if (EffectiveExpanded(key, parent.HasChildren, parent.IsContext))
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
        m_removedNodeKeys.push_back(m_nodeRows[row].NodeKey);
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
    if (!m_hierarchy || m_treeRowsInFlight)
    {
        return;
    }

    try
    {
        // By node, not key: a node without a key is keyed by its item, which this change replaced. A framework view's
        // leaf row holds no node; it has a key (TableViewRowFlattener::MakeNodeRow), so it is found by that.
        auto const item = m_view.GetAt(index);
        auto const node = m_hierarchy.NodeFromItem(item);
        int32_t row = -1;
        if (node && (TryGetIndexForNode(node, row) || (m_hasNodeRows && TryGetIndexForNodeKey(NodeKeyFor(node, item), row))))
        {
            auto& nodeRow = m_nodeRows[row];
            nodeRow.Item = item;
            if (!node.Key())
            {
                auto key = NodeKeyFor(node, item);
                if (key != nodeRow.NodeKey)
                {
                    nodeRow.NodeKey = std::move(key);
                    nodeRow.NodeKeyHash = HashNodeKey(nodeRow.NodeKey);
                    InvalidateNodeKeyIndex();
                }
            }
            m_treeRows.SetAt(static_cast<uint32_t>(row), item);
        }
    }
    catch (...)
    {
        RebuildTreeRows();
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
        auto const node = m_hierarchy.NodeFromItem(item);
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
        if (auto const strongThis = weakThis.lock())
        {
            strongThis->m_forgetQueued = false;
            auto const keys = std::exchange(strongThis->m_removedNodeKeys, {});
            for (auto const& key : keys)
            {
                int32_t row = -1;
                if (!strongThis->TryGetIndexForNodeKey(key, row))
                {
                    strongThis->m_nodeExpansion.Forget(key);
                    strongThis->m_filterOverlayCollapsed.erase(key);
                }
            }
        }
    });
    if (!m_forgetQueued)
    {
        m_removedNodeKeys.clear();
    }
}

bool TableViewRowFlattener::IsNodeExpanded(winrt::hstring const& nodeKey) const
{
    int32_t row = -1;
    if (TryGetIndexForNodeKey(nodeKey, row))
    {
        return m_nodeRows[row].IsExpanded;
    }
    return m_nodeExpansion.IsExpanded(nodeKey);
}

void TableViewRowFlattener::SetNodeExpanded(winrt::hstring const& nodeKey, bool isExpanded)
{
    if (!IsNodeKey(nodeKey))
    {
        return;
    }

    int32_t row = -1;
    const bool isVisible = TryGetIndexForNodeKey(nodeKey, row);
    if (isVisible && m_nodeRows[row].IsContext)
    {
        if (isExpanded)
        {
            m_filterOverlayCollapsed.erase(nodeKey);
        }
        else
        {
            m_filterOverlayCollapsed.insert(nodeKey);
        }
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
    m_filterOverlayCollapsed.clear();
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
    {
        auto const wasInFlight = std::exchange(m_treeRowsInFlight, true);
        auto const done = wil::scope_exit([this, wasInFlight]() noexcept { m_treeRowsInFlight = wasInFlight; });
        m_nodeExpansion.SetAllExpanded(false);
    }
    // Context rows collapse too; the overlay records the visible ones.
    for (auto const& row : m_nodeRows)
    {
        if (row.IsContext)
        {
            m_filterOverlayCollapsed.insert(row.NodeKey);
        }
    }
    RebuildTreeRows();
}

void TableViewRowFlattener::ExpandSubtree(winrt::hstring const& nodeKey)
{
    int32_t row = -1;
    if (!TryGetIndexForNodeKey(nodeKey, row))
    {
        return;
    }

    {
        // One rebuild for the whole subtree: the toggles below only record intent.
        auto const wasInFlight = std::exchange(m_treeRowsInFlight, true);
        auto const done = wil::scope_exit([this, wasInFlight]() noexcept { m_treeRowsInFlight = wasInFlight; });
        std::vector<ViewNode> stack;
        // A row without a node object is a leaf of the framework view.
        if (auto const& node = m_nodeRows[row].Node)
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
            auto const key = NodeKeyFor(node);
            m_filterOverlayCollapsed.erase(key);
            m_nodeExpansion.SetExpanded(key, true);
            for (auto const& child : children)
            {
                if (auto const childNode = child.try_as<ViewNode>())
                {
                    stack.push_back(childNode);
                }
            }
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

    auto const node = m_hierarchy.NodeFromItem(item);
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
            SetNodeExpanded(NodeKeyFor(*ancestor), true);
        }
    }
    SetNodeExpanded(NodeKeyFor(node), isExpanded);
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
    const bool isExpanded = EffectiveExpanded(nodeKey, node.HasChildren, node.IsContext);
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
            node.Children = node.Node.Children();
        }
        SubscribeToChildren(node);
        auto const children = node.Children;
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
        RemoveRowsHandler(collapsed.Children, collapsed.RowsToken);
        if (collapsed.ChildrenToken.value)
        {
            auto const children = collapsed.Children;
            auto const token = std::exchange(collapsed.ChildrenToken, {});
            ShapingHelpers::SafeRevokeWith([&] { children.VectorChanged(token); });
        }
        collapsed.Children = nullptr;
        SubscribeToNode(collapsed);
    }

    RaiseRowMetadataChanged();
    return true;
}
