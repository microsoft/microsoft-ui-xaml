#include "MuxcTraceLogging.h"
// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include "TableView.h"
#include "TableViewAutomationPeer.h"
#include "TableViewCellsPanel.h"
#include "TableViewColumn.h"
#include "TableViewGroupingHelpers.h"
#include "ResourceAccessor.h"
#include "Utils.h"

#include <UIAutomationCore.h>
#include <UIAutomationCoreApi.h>

// Shared helpers for the TableView automation peers, so the visible-column and column-header-string
// logic lives in one place instead of being copy-pasted across the peer translation units. Assumes
// pch.h (winrt type aliases) is included first, per the TableView header convention.

class TableViewTrackedItemIdentity
{
public:
    void Reset() noexcept
    {
        m_hasItem = false;
        m_isNull = false;
        m_weakItem = nullptr;
        m_strongItem = nullptr;
    }

    void Track(winrt::IInspectable const& item)
    {
        m_hasItem = true;
        m_isNull = !item;
        m_weakItem = winrt::weak_ref<winrt::IInspectable>{ nullptr };
        m_strongItem = nullptr;

        if (!item)
        {
            return;
        }

        if (item.try_as<::IWeakReferenceSource>())
        {
            m_weakItem = winrt::make_weak(item);
        }
        else
        {
            // Some app data items do not implement IWeakReferenceSource. Hold those narrowly as
            // strong identity tokens: they are ItemsSource objects, not peers/containers, so this
            // does not add a reference path back from app data to TableView.
            m_strongItem = item;
        }
    }

    bool IsTracking() const noexcept
    {
        return m_hasItem;
    }

    winrt::IInspectable Resolve() const
    {
        return m_strongItem ? m_strongItem : m_weakItem.get();
    }

    bool SameIdentityAs(winrt::IInspectable const& candidate) const
    {
        if (m_hasItem && m_isNull)
        {
            return !candidate;
        }
        auto const item = Resolve();
        return candidate && item && TableView::SameInspectableIdentity(candidate, item);
    }

private:
    bool m_hasItem{ false };
    bool m_isNull{ false };
    winrt::weak_ref<winrt::IInspectable> m_weakItem{ nullptr };
    winrt::IInspectable m_strongItem{ nullptr };
};

// A stale provider must fail rather than report coordinates that now belong to another element.
[[noreturn]] inline void ThrowElementNotAvailable()
{
    throw winrt::hresult_error(UIA_E_ELEMENTNOTAVAILABLE);
}

inline void EnsureCanAddRowToSelection(TableView& table, int32_t index)
{
    // The selection model is authoritative while selection observers are running.
    if (!table.CanSelectMultipleRows() && table.SelectedIndexInternal() >= 0 &&
        !table.IsSelected(index))
    {
        throw winrt::hresult_error(UIA_E_INVALIDOPERATION);
    }
}

// Marked composable like the IDL-generated peer bases, which ReferenceTracker relies on.
template <typename D, typename... I>
using TableViewComposableAutomationPeerT = winrt::Microsoft::UI::Xaml::Automation::Peers::AutomationPeerT<D, winrt::composable, I...>;

struct __declspec(uuid("6B1E52C4-3D7A-4F0B-9E21-8C5A0D47F3B6")) __declspec(novtable)
    ITableViewBindingAutomationPeerAccess : ::IUnknown
{
    virtual HRESULT __stdcall GetBoundContainer(_Outptr_result_maybenull_ ::IInspectable** container) noexcept = 0;
};

// Lets FindItemByProperty resolve a startAfter element that has no realized container.
struct __declspec(uuid("2F8C6A1D-5B3E-4C79-A0D4-7E91B3C25F68")) __declspec(novtable)
    ITableViewItemAutomationPeerAccess : ::IUnknown
{
    // The element's source index in `table`, or -1 when it belongs elsewhere or is no longer available.
    virtual int32_t __stdcall GetSourceIndex(::IUnknown* table) noexcept = 0;
};

inline winrt::UIElement TryGetBoundContainer(winrt::AutomationPeer const& peer)
{
    winrt::com_ptr<::IInspectable> container;
    if (auto const access = peer ? peer.try_as<ITableViewBindingAutomationPeerAccess>() : nullptr)
    {
        access->GetBoundContainer(container.put());
    }
    return container ? container.as<winrt::UIElement>() : nullptr;
}

template <typename D, typename... I>
struct TableViewBindingAutomationPeerT :
    ReferenceTracker<D, TableViewComposableAutomationPeerT, I..., ITableViewBindingAutomationPeerAccess>
{
    using AutomationPeerAnnotation = winrt::Microsoft::UI::Xaml::Automation::Peers::AutomationPeerAnnotation;
    using AutomationOrientation = winrt::Microsoft::UI::Xaml::Automation::Peers::AutomationOrientation;
    using AutomationLiveSetting = winrt::Microsoft::UI::Xaml::Automation::Peers::AutomationLiveSetting;
    using AutomationLandmarkType = winrt::Microsoft::UI::Xaml::Automation::Peers::AutomationLandmarkType;
    using AutomationHeadingLevel = winrt::Microsoft::UI::Xaml::Automation::Peers::AutomationHeadingLevel;

    winrt::hstring GetAutomationIdCore() { return Forward([](auto const& p) { return p.GetAutomationId(); }, winrt::hstring{}); }
    winrt::hstring GetHelpTextCore() { return Forward([](auto const& p) { return p.GetHelpText(); }, winrt::hstring{}); }
    bool IsContentElementCore() { return Forward([](auto const& p) { return p.IsContentElement(); }, true); }
    bool IsControlElementCore() { return Forward([](auto const& p) { return p.IsControlElement(); }, true); }
    bool IsOffscreenCore() { return Forward([](auto const& p) { return p.IsOffscreen(); }, true); }
    winrt::Rect GetBoundingRectangleCore() { return Forward([](auto const& p) { return p.GetBoundingRectangle(); }, winrt::Rect{}); }
    winrt::Point GetClickablePointCore() { return Forward([](auto const& p) { return p.GetClickablePoint(); }, winrt::Point{}); }
    bool HasKeyboardFocusCore() { return Forward([](auto const& p) { return p.HasKeyboardFocus(); }, false); }
    bool IsKeyboardFocusableCore() { return Forward([](auto const& p) { return p.IsKeyboardFocusable(); }, false); }
    int32_t GetPositionInSetCore() { return Forward([](auto const& p) { return p.GetPositionInSet(); }, -1); }
    int32_t GetSizeOfSetCore() { return Forward([](auto const& p) { return p.GetSizeOfSet(); }, -1); }
    int32_t GetLevelCore() { return Forward([](auto const& p) { return p.GetLevel(); }, -1); }
    winrt::hstring GetAcceleratorKeyCore() { return Forward([](auto const& p) { return p.GetAcceleratorKey(); }, winrt::hstring{}); }
    winrt::hstring GetAccessKeyCore() { return Forward([](auto const& p) { return p.GetAccessKey(); }, winrt::hstring{}); }
    winrt::hstring GetItemStatusCore() { return Forward([](auto const& p) { return p.GetItemStatus(); }, winrt::hstring{}); }
    winrt::hstring GetItemTypeCore() { return Forward([](auto const& p) { return p.GetItemType(); }, winrt::hstring{}); }
    winrt::hstring GetFullDescriptionCore() { return Forward([](auto const& p) { return p.GetFullDescription(); }, winrt::hstring{}); }
    winrt::hstring GetLocalizedLandmarkTypeCore() { return Forward([](auto const& p) { return p.GetLocalizedLandmarkType(); }, winrt::hstring{}); }
    winrt::AutomationPeer GetLabeledByCore() { return Forward([](auto const& p) { return p.GetLabeledBy(); }, winrt::AutomationPeer{ nullptr }); }
    winrt::IVectorView<winrt::AutomationPeer> GetControlledPeersCore() { return Forward([](auto const& p) { return p.GetControlledPeers(); }, winrt::IVectorView<winrt::AutomationPeer>{ nullptr }); }
    winrt::IIterable<winrt::AutomationPeer> GetDescribedByCore() { return ForwardPeerCollection(&winrt::AutomationProperties::GetDescribedBy); }
    winrt::IIterable<winrt::AutomationPeer> GetFlowsToCore() { return ForwardPeerCollection(&winrt::AutomationProperties::GetFlowsTo); }
    winrt::IIterable<winrt::AutomationPeer> GetFlowsFromCore() { return ForwardPeerCollection(&winrt::AutomationProperties::GetFlowsFrom); }
    winrt::IVector<AutomationPeerAnnotation> GetAnnotationsCore() { return Forward([](auto const& p) { return p.GetAnnotations(); }, winrt::IVector<AutomationPeerAnnotation>{ nullptr }); }
    AutomationOrientation GetOrientationCore() { return Forward([](auto const& p) { return p.GetOrientation(); }, AutomationOrientation::None); }
    AutomationLiveSetting GetLiveSettingCore() { return Forward([](auto const& p) { return p.GetLiveSetting(); }, AutomationLiveSetting::Off); }
    AutomationLandmarkType GetLandmarkTypeCore() { return Forward([](auto const& p) { return p.GetLandmarkType(); }, AutomationLandmarkType::None); }
    AutomationHeadingLevel GetHeadingLevelCore() { return Forward([](auto const& p) { return p.GetHeadingLevel(); }, AutomationHeadingLevel::None); }
    bool IsPasswordCore() { return Forward([](auto const& p) { return p.IsPassword(); }, false); }
    bool IsRequiredForFormCore() { return Forward([](auto const& p) { return p.IsRequiredForForm(); }, false); }
    bool IsPeripheralCore() { return Forward([](auto const& p) { return p.IsPeripheral(); }, false); }
    bool IsDataValidForFormCore() { return Forward([](auto const& p) { return p.IsDataValidForForm(); }, true); }
    bool IsDialogCore() { return Forward([](auto const& p) { return p.IsDialog(); }, false); }

    HRESULT __stdcall GetBoundContainer(::IInspectable** container) noexcept override
    {
    return ::WinUIAbiTrace<::XamlTelemetry>::Invoke(this, __FUNCSIG__, _ReturnAddress(), [&]() -> HRESULT
    {

        *container = nullptr;
        try
        {
            if (auto const element = static_cast<D*>(this)->TryBoundContainer())
            {
                winrt::copy_to_abi(element, *reinterpret_cast<void**>(container));
            }
            return S_OK;
        }
        catch (...)
        {
            return winrt::to_hresult();
        }

    });
}

protected:
    // Current while the container's peer still has this as EventsSource (compared by COM identity).
    bool IsEventsSourceOf(winrt::AutomationPeer const& containerPeer)
    {
        auto const source = containerPeer ? containerPeer.EventsSource() : nullptr;
        return source && source == this->get_strong().template as<winrt::AutomationPeer>();
    }

private:
    template <typename Fn, typename T>
    T Forward(Fn&& forward, T fallback)
    {
        return static_cast<D*>(this)->ForwardToContainerPeer(std::forward<Fn>(forward), std::move(fallback));
    }

    // No peer getter exists for these, so read the container's AutomationProperties directly.
    using ElementsGetter = winrt::IVector<winrt::DependencyObject>(*)(winrt::DependencyObject const&);
    winrt::IIterable<winrt::AutomationPeer> ForwardPeerCollection(ElementsGetter getElements)
    {
        return Forward([getElements](auto const& p) -> winrt::IIterable<winrt::AutomationPeer>
        {
            auto const owner = p.template try_as<winrt::FrameworkElementAutomationPeer>();
            auto const elements = owner ? getElements(owner.Owner()) : nullptr;
            if (!elements || elements.Size() == 0)
            {
                return nullptr;
            }
            auto peers = winrt::single_threaded_vector<winrt::AutomationPeer>();
            for (auto const& element : elements)
            {
                if (auto const uiElement = element.template try_as<winrt::UIElement>())
                {
                    if (auto const peer = winrt::FrameworkElementAutomationPeer::CreatePeerForElement(uiElement))
                    {
                        peers.Append(peer);
                    }
                }
            }
            return peers;
        }, winrt::IIterable<winrt::AutomationPeer>{ nullptr });
    }
};

// Best effort and never throws; the text is built only when a client listens.
inline void RaiseTableViewNotification(
    const winrt::UIElement& element,
    winrt::AutomationNotificationKind kind,
    const std::function<winrt::hstring()>& text,
    const wchar_t* activityId) noexcept
{
    try
    {
        if (!element || !winrt::AutomationPeer::ListenerExists(winrt::AutomationEvents::Notification))
        {
            return;
        }
        auto const peer = winrt::FrameworkElementAutomationPeer::FromElement(element);
        auto const message = peer ? text() : winrt::hstring{};
        if (!message.empty())
        {
            peer.RaiseNotificationEvent(kind, winrt::AutomationNotificationProcessing::MostRecent, message, activityId);
        }
    }
    catch (...)
    {
    }
}

// Resource lookups feeding UIA are supplementary: degrade instead of letting a missing PRI (a host
// app that does not merge the control's resources) escape into a UIA call.
inline winrt::hstring TryGetLocalizedString(const std::wstring_view& resourceName)
{
    try
    {
        return ResourceAccessor::GetLocalizedStringResource(resourceName);
    }
    catch (...)
    {
        return {};
    }
}

inline winrt::hstring LocalizedOrFallbackForTableViewAutomation(std::wstring_view resourceName, std::wstring_view fallback) noexcept
{
    try
    {
        if (auto const resolved = ResourceAccessor::GetLocalizedStringResource(resourceName); !resolved.empty())
        {
            return resolved;
        }
    }
    catch (...)
    {
    }

    return winrt::hstring{ fallback };
}

inline winrt::hstring FormatLocalizedOrFallback(
    std::wstring_view resourceName,
    std::wstring_view fallback,
    wchar_t const* first,
    wchar_t const* second,
    std::wstring_view finalSeparator) noexcept
{
    auto const format = LocalizedOrFallbackForTableViewAutomation(resourceName, fallback);
    if (auto const formatted = StringUtil::FormatString(format, first, second, L"", L""); !formatted.empty())
    {
        return formatted;
    }

    if (auto const formatted = StringUtil::FormatString(fallback, first, second, L"", L""); !formatted.empty())
    {
        return formatted;
    }

    return winrt::hstring{ std::wstring{ first } + std::wstring{ finalSeparator } + second };
}

inline winrt::hstring FormatUIntForItemName(uint64_t value) noexcept
{
    try
    {
        if (auto const formatter = TableViewDetails::CreateCurrentCultureDecimalFormatter())
        {
            formatter.FractionDigits(0);
            return formatter.FormatUInt(value);
        }
    }
    catch (...)
    {
    }

    return winrt::to_hstring(value);
}

inline winrt::hstring FormatDoubleForItemName(double value) noexcept
{
    try
    {
        if (auto const formatter = TableViewDetails::CreateCurrentCultureDecimalFormatter())
        {
            formatter.FractionDigits(0);
            return formatter.FormatDouble(value);
        }
    }
    catch (...)
    {
    }

    return winrt::to_hstring(value);
}

inline bool IsVisibleColumn(winrt::TableViewColumn const& column)
{
    return column && column.Visibility() == winrt::Visibility::Visible;
}

inline winrt::AutomationPeer GetRealizedColumnHeaderPeer(
    winrt::TableView const& table,
    winrt::TableViewColumn const& column)
{
    if (!table || !IsVisibleColumn(column) ||
        winrt::get_self<TableViewColumn>(column)->GetOwningTableView() != table)
    {
        return nullptr;
    }

    if (auto const tablePeer = winrt::FrameworkElementAutomationPeer::CreatePeerForElement(table)
            .try_as<winrt::TableViewAutomationPeer>())
    {
        if (auto const headerPeer = winrt::get_self<TableViewAutomationPeer>(tablePeer)
                ->GetOrCreateColumnHeaderPeer(table, column))
        {
            return headerPeer;
        }
    }

    if (auto const host = winrt::get_self<TableView>(table)->GetHeaderHostInternal())
    {
        if (auto const header = TableViewCellsPanel::CellForColumn(host, column))
        {
            return winrt::FrameworkElementAutomationPeer::CreatePeerForElement(header);
        }
    }
    return nullptr;
}

// Stringifies a data item for UIA. Shared by the TableView peer's item search and the row peer's
// name fallback, so both describe the same item the same way.
inline winrt::hstring ItemToName(winrt::IInspectable const& item)
{
    // Boxed WinRT primitives surface as IPropertyValue, not IStringable.
    if (auto const propValue = item.try_as<winrt::IPropertyValue>())
    {
        switch (propValue.Type())
        {
        case winrt::PropertyType::String:  return propValue.GetString();
        case winrt::PropertyType::Boolean: return propValue.GetBoolean() ? LocalizedOrFallbackForTableViewAutomation(SR_TableViewBooleanTrue, L"True") : LocalizedOrFallbackForTableViewAutomation(SR_TableViewBooleanFalse, L"False");
        case winrt::PropertyType::Int16:   return TableViewDetails::FormatIntegerForCurrentCulture(propValue.GetInt16());
        case winrt::PropertyType::Int32:   return TableViewDetails::FormatIntegerForCurrentCulture(propValue.GetInt32());
        case winrt::PropertyType::Int64:   return TableViewDetails::FormatIntegerForCurrentCulture(propValue.GetInt64());
        case winrt::PropertyType::UInt8:   return FormatUIntForItemName(propValue.GetUInt8());
        case winrt::PropertyType::UInt16:  return FormatUIntForItemName(propValue.GetUInt16());
        case winrt::PropertyType::UInt32:  return FormatUIntForItemName(propValue.GetUInt32());
        case winrt::PropertyType::UInt64:  return FormatUIntForItemName(propValue.GetUInt64());
        case winrt::PropertyType::Single:  return FormatDoubleForItemName(propValue.GetSingle());
        case winrt::PropertyType::Double:  return FormatDoubleForItemName(propValue.GetDouble());
        default: break;
        }
    }

    if (auto const stringable = item.try_as<winrt::IStringable>())
    {
        return stringable.ToString();
    }

    return {};
}

inline winrt::hstring GroupInfoToName(winrt::TableViewGroupInfo const& info)
{
    const auto keyText = info.KeyText();
    const auto countText = info.ItemCountText();
    if (!keyText.empty() && !countText.empty())
    {
        return FormatLocalizedOrFallback(SR_TableViewGroupHeaderNameFormat, L"%1!s! %2!s!", keyText.c_str(), countText.c_str(), L" ");
    }
    return keyText;
}

inline int32_t CountVisibleColumns(winrt::IVector<winrt::TableViewColumn> const& columns)
{
    int32_t count = 0;
    for (auto const& column : columns)
    {
        if (IsVisibleColumn(column))
        {
            ++count;
        }
    }
    return count;
}

// Position among visible columns in logical order, or -1 when `target` is missing or not visible.
inline int32_t VisibleColumnIndexOf(winrt::IVector<winrt::TableViewColumn> const& columns, winrt::TableViewColumn const& target)
{
    if (!columns || !IsVisibleColumn(target))
    {
        return -1;
    }
    int32_t visible = 0;
    for (auto const& column : columns)
    {
        if (column == target)
        {
            return visible;
        }
        if (IsVisibleColumn(column))
        {
            ++visible;
        }
    }
    return -1;
}

constexpr int32_t c_maxCellContentChildrenPerLevel = 32;

inline bool ShouldWalkCellContentSubtree(winrt::FrameworkElement const& content)
{
    return content &&
        (content.try_as<winrt::ContentPresenter>() ||
            content.try_as<winrt::Panel>() ||
            content.try_as<winrt::Border>());
}

inline winrt::hstring GetExplicitCellContentName(
    winrt::FrameworkElement const& content, bool allowPeerCreation)
{
    if (auto const name = winrt::AutomationProperties::GetName(content); !name.empty())
    {
        return name;
    }
    if (auto const label = winrt::AutomationProperties::GetLabeledBy(content))
    {
        auto const peer = allowPeerCreation
            ? winrt::FrameworkElementAutomationPeer::CreatePeerForElement(label)
            : winrt::FrameworkElementAutomationPeer::FromElement(label);
        if (peer)
        {
            if (auto const name = peer.GetName(); !name.empty())
            {
                return name;
            }
        }
    }
    return {};
}

// Returns the text a cell displays: the column-generated TextBlock's text, else the content's own
// computed UIA name. Shared so a cell's name and the row name composed from its cells agree.
//
// allowPeerCreation gates the fallback: CreatePeerForElement does not just read a name, it creates
// and permanently attaches a peer. Worth it for a cell naming itself; not for the row name, which
// walks every cell on every name query, so it passes false and only reads already-realized content.
inline winrt::hstring GetCellContentName(
    winrt::FrameworkElement const& content, bool allowPeerCreation, uint32_t depth, uint32_t& remaining)
{
    if (!content || content.Visibility() != winrt::Visibility::Visible || depth == 0 || remaining == 0)
    {
        return {};
    }
    --remaining;

    if (auto const name = GetExplicitCellContentName(content, allowPeerCreation); !name.empty())
    {
        return name;
    }
    if (auto const textBlock = content.try_as<winrt::TextBlock>())
    {
        return textBlock.Text();
    }

    // Templated presenter peers can stringify the data object instead of the visible template.
    auto const presenter = content.try_as<winrt::ContentPresenter>();
    if (!presenter || !presenter.ContentTemplate())
    {
        auto const peer = allowPeerCreation
            ? winrt::FrameworkElementAutomationPeer::CreatePeerForElement(content)
            : winrt::FrameworkElementAutomationPeer::FromElement(content);
        if (peer)
        {
            if (auto const name = peer.GetName(); !name.empty())
            {
                return name;
            }
        }
    }

    // A named control describes its own content; do not repeat its inner interactive labels.
    // Only traverse layout wrappers, and bound the work of each cell-name query.
    // Per-level cap retained: removing it destabilised the column-header peers.
    if (ShouldWalkCellContentSubtree(content))
    {
        const auto count = winrt::VisualTreeHelper::GetChildrenCount(content);
        for (int32_t i = 0; i < count && i < c_maxCellContentChildrenPerLevel && remaining > 0; ++i)
        {
            if (auto const child = winrt::VisualTreeHelper::GetChild(content, i).try_as<winrt::FrameworkElement>())
            {
                if (auto const name = GetCellContentName(child, allowPeerCreation, depth - 1, remaining);
                    !name.empty())
                {
                    return name;
                }
            }
        }
    }
    return {};
}

// The name UIA uses for a column: its string header, else an element header's own name (hidden
// headers collapse their header cells), else the name its realized header item exposes, which is
// the only source for an object or templated header.
inline winrt::hstring ResolveColumnAccessibleName(winrt::TableView const& table, winrt::TableViewColumn const& column)
{
    if (auto const headerString = TableViewDetails::TryGetColumnHeaderText(column))
    {
        return *headerString;
    }

    if (auto const headerElement = column ? column.Header().try_as<winrt::FrameworkElement>() : nullptr)
    {
        uint32_t remaining = 32;
        if (auto const name = GetCellContentName(headerElement, false /* allowPeerCreation */, 8, remaining); !name.empty())
        {
            return name;
        }
    }

    if (table)
    {
        if (auto const headerPeer = GetRealizedColumnHeaderPeer(table, column))
        {
            return headerPeer.GetName();
        }
    }

    return {};
}

inline winrt::FrameworkElement GetCellContentElement(winrt::FrameworkElement const& cell)
{
    if (!cell)
    {
        return nullptr;
    }
    if (auto const border = cell.try_as<winrt::Border>())
    {
        return border.Child().try_as<winrt::FrameworkElement>();
    }
    if (auto const grid = cell.try_as<winrt::Grid>(); grid && grid.Tag().try_as<winrt::TableViewColumn>())
    {
        auto const children = grid.Children();
        return children.Size() ? children.GetAt(0).try_as<winrt::FrameworkElement>() : nullptr;
    }
    return cell;
}

inline winrt::FrameworkElement GetCellAutomationContent(winrt::FrameworkElement const& cell)
{
    return GetCellContentElement(cell);
}

inline bool IsFocusableCellContent(winrt::UIElement const& element)
{
    if (!element || element.Visibility() != winrt::Visibility::Visible)
    {
        return false;
    }

    auto const control = element.try_as<winrt::Control>();
    return control && control.IsEnabled() && control.IsTabStop();
}

inline bool ContainsFocusableElement(
    winrt::UIElement const& element,
    uint32_t depthBudget = 8,
    uint32_t* remainingBudget = nullptr)
{
    uint32_t localBudget = 64;
    auto budget = remainingBudget ? remainingBudget : &localBudget;
    if (!element || element.Visibility() != winrt::Visibility::Visible || depthBudget == 0 || *budget == 0)
    {
        return false;
    }

    --(*budget);
    if (IsFocusableCellContent(element))
    {
        return true;
    }

    auto const childCount = winrt::VisualTreeHelper::GetChildrenCount(element);
    for (int32_t i = 0; i < childCount && i < c_maxCellContentChildrenPerLevel && *budget > 0; ++i)
    {
        if (auto const child = winrt::VisualTreeHelper::GetChild(element, i).try_as<winrt::UIElement>())
        {
            if (ContainsFocusableElement(child, depthBudget - 1, budget))
            {
                return true;
            }
        }
    }

    return false;
}

inline bool HasInteractiveCellContent(winrt::FrameworkElement const& cell)
{
    return ContainsFocusableElement(GetCellAutomationContent(cell));
}

// A text control's built-in copy menu is its default value, not an app menu; reading the local value
// first also avoids creating that default flyout. A Style-set flyout on a text control is not counted.
inline bool HasAppContextFlyout(winrt::UIElement const& element)
{
    if (element.try_as<winrt::TextBlock>() || element.try_as<winrt::RichTextBlock>() ||
        element.try_as<winrt::RichTextBlockOverflow>() || element.try_as<winrt::TextBox>() ||
        element.try_as<winrt::RichEditBox>() || element.try_as<winrt::PasswordBox>())
    {
        // A local binding that resolves to null, or fails, leaves the built-in menu in effect.
        auto const local = element.ReadLocalValue(winrt::UIElement::ContextFlyoutProperty());
        if (!local || local == winrt::DependencyProperty::UnsetValue())
        {
            return false;
        }
        auto const flyout = element.ContextFlyout();
        return flyout && !(local.try_as<winrt::Microsoft::UI::Xaml::Data::BindingExpression>() && flyout.try_as<winrt::Microsoft::UI::Xaml::Controls::TextCommandBarFlyout>());
    }
    return element.ContextFlyout() != nullptr;
}

// An inline Hyperlink (directly or in nested Spans such as Bold/Italic) in a TextBlock or a RichTextBlock paragraph.
inline winrt::Microsoft::UI::Xaml::Documents::Hyperlink FindHyperlink(winrt::UIElement const& element)
{
    using namespace winrt::Microsoft::UI::Xaml::Documents;
    std::function<Hyperlink(InlineCollection const&, int32_t)> findLink = [&findLink](InlineCollection const& inlines, int32_t depth) -> Hyperlink
    {
        for (auto const& item : inlines)
        {
            if (auto const link = item.try_as<Hyperlink>())
            {
                return link;
            }
            if (auto const span = item.try_as<Span>(); span && depth > 0)
            {
                if (auto const link = findLink(span.Inlines(), depth - 1))
                {
                    return link;
                }
            }
        }
        return nullptr;
    };
    constexpr int32_t maxSpanDepth = 4;
    if (auto const textBlock = element.try_as<winrt::TextBlock>())
    {
        return findLink(textBlock.Inlines(), maxSpanDepth);
    }
    if (auto const richText = element.try_as<winrt::RichTextBlock>())
    {
        for (auto const& block : richText.Blocks())
        {
            if (auto const paragraph = block.try_as<Paragraph>())
            {
                if (auto const link = findLink(paragraph.Inlines(), maxSpanDepth))
                {
                    return link;
                }
            }
        }
    }
    return nullptr;
}

inline bool HasHyperlink(winrt::UIElement const& element)
{
    return FindHyperlink(element) != nullptr;
}
// Focusable controls, inline hyperlinks, app context menus or a nested TableView below element. A
// subtree too deep to scan is assumed interactive rather than made unreachable. IsTabStop is not
// consulted for TableView-suppressed tab stops; callers pass isSuppressed for those.
inline bool HasActionableContent(
    winrt::DependencyObject const& element, int32_t depth, int32_t& budget,
    std::function<bool(winrt::UIElement const&)> const& isSuppressed = nullptr)
{
    const int32_t count = winrt::VisualTreeHelper::GetChildrenCount(element);
    if (count > 0 && (depth <= 0 || budget <= 0))
    {
        return true;
    }

    for (int32_t i = 0; i < count && i < c_maxCellContentChildrenPerLevel; ++i)
    {
        auto const child = winrt::VisualTreeHelper::GetChild(element, i).try_as<winrt::UIElement>();
        if (!child || child.Visibility() != winrt::Visibility::Visible)
        {
            continue;
        }
        // Nothing under a disabled Control can take focus.
        if (auto const control = child.try_as<winrt::Control>(); control && !control.IsEnabled())
        {
            continue;
        }
        --budget;
        // A non-Control UIElement (Grid, Border) with IsTabStop is focusable too, as Enter's FindFirstFocusableElement sees it.
        if (IsFocusableCellContent(child) || (!child.try_as<winrt::Control>() && child.IsTabStop()) ||
            HasAppContextFlyout(child) || child.try_as<winrt::TableView>() ||
            (isSuppressed && isSuppressed(child)) || HasHyperlink(child) ||
            HasActionableContent(child, depth - 1, budget, isSuppressed))
        {
            return true;
        }
    }
    // Children past the per-level cap were not scanned; like an over-budget subtree, assume interactive.
    return count > c_maxCellContentChildrenPerLevel;
}

inline void SetAccessibilityViewIfNeeded(
    winrt::FrameworkElement const& element,
    winrt::AccessibilityView const& view)
{
    if (element && winrt::AutomationProperties::GetAccessibilityView(element) != view)
    {
        winrt::AutomationProperties::SetAccessibilityView(element, view);
    }
}

inline bool ShouldPreserveCellContentElement(winrt::FrameworkElement const& element)
{
    if (!element)
    {
        return false;
    }

    if (element.try_as<winrt::ProgressBar>())
    {
        return true;
    }

    if (element.try_as<winrt::Image>())
    {
        return !winrt::AutomationProperties::GetName(element).empty() ||
            static_cast<bool>(winrt::AutomationProperties::GetLabeledBy(element));
    }

    return false;
}

inline void SetCellContentAccessibilityViewRaw(winrt::FrameworkElement const& root, uint32_t depthBudget = 8)
{
    if (!root || root.Visibility() != winrt::Visibility::Visible || depthBudget == 0 ||
        ShouldPreserveCellContentElement(root))
    {
        return;
    }

    SetAccessibilityViewIfNeeded(root, winrt::AccessibilityView::Raw);

    auto const childCount = winrt::VisualTreeHelper::GetChildrenCount(root);
    for (int32_t i = 0; i < childCount && i < c_maxCellContentChildrenPerLevel; ++i)
    {
        if (auto const child = winrt::VisualTreeHelper::GetChild(root, i).try_as<winrt::FrameworkElement>())
        {
            SetCellContentAccessibilityViewRaw(child, depthBudget - 1);
        }
    }
}

inline void SetInteractiveCellContentAccessibilityViewContent(winrt::FrameworkElement const& root, uint32_t depthBudget = 8)
{
    if (!root || root.Visibility() != winrt::Visibility::Visible || depthBudget == 0)
    {
        return;
    }

    if (IsFocusableCellContent(root))
    {
        SetAccessibilityViewIfNeeded(root, winrt::AccessibilityView::Content);
        return;
    }

    auto const childCount = winrt::VisualTreeHelper::GetChildrenCount(root);
    for (int32_t i = 0; i < childCount && i < c_maxCellContentChildrenPerLevel; ++i)
    {
        if (auto const child = winrt::VisualTreeHelper::GetChild(root, i).try_as<winrt::FrameworkElement>())
        {
            SetInteractiveCellContentAccessibilityViewContent(child, depthBudget - 1);
        }
    }
}

inline winrt::hstring GetCellDisplayText(winrt::FrameworkElement const& cell, bool allowPeerCreation = true)
{
    auto const content = GetCellContentElement(cell);
    uint32_t remaining = 32;
    return GetCellContentName(content, allowPeerCreation, 8, remaining);
}
