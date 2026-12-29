// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include <XamlTailored.h>
#include <UIAPropertyIdMappingIntegrationTests.h>
#include <TestCleanupWrapper.h>
#include <UIAutomationHelper.h>
#include <UiaCoverageTestHelpers.h>
#include <string>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace Microsoft::UI::Xaml::Tests::Automation::UiaCoverage;
using namespace test_infra;

namespace PropertyIdMappingMocks
{
    using AutomationControlType = xaml_automation_peers::AutomationControlType;

    // Peer whose control type is chosen by the test.
    [::Windows::Foundation::Metadata::WebHostHiddenAttribute]
    ref class ControlTypeSwitchPeer sealed : public xaml_automation_peers::FrameworkElementAutomationPeer
    {
    public:
        ControlTypeSwitchPeer(xaml::FrameworkElement^ owner) : xaml_automation_peers::FrameworkElementAutomationPeer(owner), m_controlType(AutomationControlType::Custom) {}

    internal:
        AutomationControlType m_controlType;

    protected:
        AutomationControlType GetAutomationControlTypeCore() override
        {
            return m_controlType;
        }
    };

    [::Windows::Foundation::Metadata::WebHostHiddenAttribute]
    ref class ControlTypeSwitchHost sealed : public xaml_controls::Button
    {
    protected:
        xaml_automation_peers::AutomationPeer^ OnCreateAutomationPeer() override
        {
            return ref new ControlTypeSwitchPeer(this);
        }
    };
}

namespace
{
    namespace xa = ::Microsoft::UI::Xaml::Automation;
    using PropertyValue = ::Windows::Foundation::PropertyValue;

    enum class ValueKind
    {
        Bool,
        Enum,     // Raised as a boxed XAML enum, which XAML reports as a VT_I4 value.
        PlainInt, // Raised as a boxed Int32 and again with an empty value (see IsRaisedWithEmptyValueToo).
        Double,
        Float,    // Raised as a boxed Single and again with an empty value (see IsRaisedWithEmptyValueToo).
        String,
        None, // Element, element-array and number-array properties: raised with empty old and new values.
    };

    struct PropertyCase
    {
        xa::AutomationProperty^ property;
        PROPERTYID uiaProperty;
        ValueKind kind;
        const wchar_t* name;
        Platform::Object^ enumValue = nullptr; // ValueKind::Enum: the boxed enum value raised as the new value.
        int enumNumber = 0;                    // ValueKind::Enum: the UIA value of enumValue.
    };

    // Every element and pattern automation property with a documented UIA property, except Annotations and the
    // landmark/heading properties (see the tests below) and ControlledPeers (see AutomationPeerIntegrationTests).
    std::vector<PropertyCase> GetMappedPropertyCases()
    {
        using E = xa::AutomationElementIdentifiers;
        std::vector<PropertyCase> cases =
        {
            { E::AcceleratorKeyProperty, UIA_AcceleratorKeyPropertyId, ValueKind::String, L"AcceleratorKey" },
            { E::AccessKeyProperty, UIA_AccessKeyPropertyId, ValueKind::String, L"AccessKey" },
            { E::AutomationIdProperty, UIA_AutomationIdPropertyId, ValueKind::String, L"AutomationId" },
            { E::BoundingRectangleProperty, UIA_BoundingRectanglePropertyId, ValueKind::None, L"BoundingRectangle" },
            { E::ClassNameProperty, UIA_ClassNamePropertyId, ValueKind::String, L"ClassName" },
            { E::ClickablePointProperty, UIA_ClickablePointPropertyId, ValueKind::None, L"ClickablePoint" },
            { E::ControlTypeProperty, UIA_ControlTypePropertyId, ValueKind::PlainInt, L"ControlType" },
            { E::HasKeyboardFocusProperty, UIA_HasKeyboardFocusPropertyId, ValueKind::Bool, L"HasKeyboardFocus" },
            { E::HelpTextProperty, UIA_HelpTextPropertyId, ValueKind::String, L"HelpText" },
            { E::IsContentElementProperty, UIA_IsContentElementPropertyId, ValueKind::Bool, L"IsContentElement" },
            { E::IsControlElementProperty, UIA_IsControlElementPropertyId, ValueKind::Bool, L"IsControlElement" },
            { E::IsEnabledProperty, UIA_IsEnabledPropertyId, ValueKind::Bool, L"IsEnabled" },
            { E::IsKeyboardFocusableProperty, UIA_IsKeyboardFocusablePropertyId, ValueKind::Bool, L"IsKeyboardFocusable" },
            { E::IsOffscreenProperty, UIA_IsOffscreenPropertyId, ValueKind::Bool, L"IsOffscreen" },
            { E::IsPasswordProperty, UIA_IsPasswordPropertyId, ValueKind::Bool, L"IsPassword" },
            { E::IsRequiredForFormProperty, UIA_IsRequiredForFormPropertyId, ValueKind::Bool, L"IsRequiredForForm" },
            { E::ItemStatusProperty, UIA_ItemStatusPropertyId, ValueKind::String, L"ItemStatus" },
            { E::ItemTypeProperty, UIA_ItemTypePropertyId, ValueKind::String, L"ItemType" },
            { E::LabeledByProperty, UIA_LabeledByPropertyId, ValueKind::None, L"LabeledBy" },
            { E::LocalizedControlTypeProperty, UIA_LocalizedControlTypePropertyId, ValueKind::String, L"LocalizedControlType" },
            { E::NameProperty, UIA_NamePropertyId, ValueKind::String, L"Name" },
            { E::OrientationProperty, UIA_OrientationPropertyId, ValueKind::Enum, L"Orientation", static_cast<Platform::Object^>(xaml_automation_peers::AutomationOrientation::Horizontal), 1 },
            { E::LiveSettingProperty, UIA_LiveSettingPropertyId, ValueKind::Enum, L"LiveSetting", static_cast<Platform::Object^>(xaml_automation_peers::AutomationLiveSetting::Assertive), 2 },
            { E::PositionInSetProperty, UIA_PositionInSetPropertyId, ValueKind::PlainInt, L"PositionInSet" },
            { E::SizeOfSetProperty, UIA_SizeOfSetPropertyId, ValueKind::PlainInt, L"SizeOfSet" },
            { E::LevelProperty, UIA_LevelPropertyId, ValueKind::PlainInt, L"Level" },
            { E::IsPeripheralProperty, UIA_IsPeripheralPropertyId, ValueKind::Bool, L"IsPeripheral" },
            { E::IsDataValidForFormProperty, UIA_IsDataValidForFormPropertyId, ValueKind::Bool, L"IsDataValidForForm" },
            { E::FullDescriptionProperty, UIA_FullDescriptionPropertyId, ValueKind::String, L"FullDescription" },
            { E::DescribedByProperty, UIA_DescribedByPropertyId, ValueKind::None, L"DescribedBy" },
            { E::FlowsToProperty, UIA_FlowsToPropertyId, ValueKind::None, L"FlowsTo" },
            { E::FlowsFromProperty, UIA_FlowsFromPropertyId, ValueKind::None, L"FlowsFrom" },
            { E::IsDialogProperty, UIA_IsDialogPropertyId, ValueKind::Bool, L"IsDialog" },
            { E::CultureProperty, UIA_CulturePropertyId, ValueKind::PlainInt, L"Culture" },

            { xa::AnnotationPatternIdentifiers::AnnotationTypeIdProperty, UIA_AnnotationAnnotationTypeIdPropertyId, ValueKind::Enum, L"Annotation.AnnotationTypeId", static_cast<Platform::Object^>(xa::AnnotationType::Comment), 60003 },
            { xa::AnnotationPatternIdentifiers::AnnotationTypeNameProperty, UIA_AnnotationAnnotationTypeNamePropertyId, ValueKind::String, L"Annotation.AnnotationTypeName" },
            { xa::AnnotationPatternIdentifiers::AuthorProperty, UIA_AnnotationAuthorPropertyId, ValueKind::String, L"Annotation.Author" },
            { xa::AnnotationPatternIdentifiers::DateTimeProperty, UIA_AnnotationDateTimePropertyId, ValueKind::String, L"Annotation.DateTime" },
            { xa::AnnotationPatternIdentifiers::TargetProperty, UIA_AnnotationTargetPropertyId, ValueKind::None, L"Annotation.Target" },
            { xa::DockPatternIdentifiers::DockPositionProperty, UIA_DockDockPositionPropertyId, ValueKind::Enum, L"Dock.DockPosition", static_cast<Platform::Object^>(xa::DockPosition::Fill), 4 },
            { xa::DragPatternIdentifiers::DropEffectProperty, UIA_DragDropEffectPropertyId, ValueKind::String, L"Drag.DropEffect" },
            { xa::DragPatternIdentifiers::DropEffectsProperty, UIA_DragDropEffectsPropertyId, ValueKind::None, L"Drag.DropEffects" },
            { xa::DragPatternIdentifiers::GrabbedItemsProperty, UIA_DragGrabbedItemsPropertyId, ValueKind::None, L"Drag.GrabbedItems" },
            { xa::DragPatternIdentifiers::IsGrabbedProperty, UIA_DragIsGrabbedPropertyId, ValueKind::Bool, L"Drag.IsGrabbed" },
            { xa::DropTargetPatternIdentifiers::DropTargetEffectProperty, UIA_DropTargetDropTargetEffectPropertyId, ValueKind::String, L"DropTarget.DropTargetEffect" },
            { xa::DropTargetPatternIdentifiers::DropTargetEffectsProperty, UIA_DropTargetDropTargetEffectsPropertyId, ValueKind::None, L"DropTarget.DropTargetEffects" },
            { xa::ExpandCollapsePatternIdentifiers::ExpandCollapseStateProperty, UIA_ExpandCollapseExpandCollapseStatePropertyId, ValueKind::Enum, L"ExpandCollapse.ExpandCollapseState", static_cast<Platform::Object^>(xa::ExpandCollapseState::Expanded), 1 },
            { xa::GridItemPatternIdentifiers::ColumnProperty, UIA_GridItemColumnPropertyId, ValueKind::PlainInt, L"GridItem.Column" },
            { xa::GridItemPatternIdentifiers::ColumnSpanProperty, UIA_GridItemColumnSpanPropertyId, ValueKind::PlainInt, L"GridItem.ColumnSpan" },
            { xa::GridItemPatternIdentifiers::ContainingGridProperty, UIA_GridItemContainingGridPropertyId, ValueKind::None, L"GridItem.ContainingGrid" },
            { xa::GridItemPatternIdentifiers::RowProperty, UIA_GridItemRowPropertyId, ValueKind::PlainInt, L"GridItem.Row" },
            { xa::GridItemPatternIdentifiers::RowSpanProperty, UIA_GridItemRowSpanPropertyId, ValueKind::PlainInt, L"GridItem.RowSpan" },
            { xa::GridPatternIdentifiers::ColumnCountProperty, UIA_GridColumnCountPropertyId, ValueKind::PlainInt, L"Grid.ColumnCount" },
            { xa::GridPatternIdentifiers::RowCountProperty, UIA_GridRowCountPropertyId, ValueKind::PlainInt, L"Grid.RowCount" },
            { xa::MultipleViewPatternIdentifiers::CurrentViewProperty, UIA_MultipleViewCurrentViewPropertyId, ValueKind::PlainInt, L"MultipleView.CurrentView" },
            { xa::MultipleViewPatternIdentifiers::SupportedViewsProperty, UIA_MultipleViewSupportedViewsPropertyId, ValueKind::None, L"MultipleView.SupportedViews" },
            { xa::RangeValuePatternIdentifiers::IsReadOnlyProperty, UIA_RangeValueIsReadOnlyPropertyId, ValueKind::Bool, L"RangeValue.IsReadOnly" },
            { xa::RangeValuePatternIdentifiers::LargeChangeProperty, UIA_RangeValueLargeChangePropertyId, ValueKind::Double, L"RangeValue.LargeChange" },
            { xa::RangeValuePatternIdentifiers::MaximumProperty, UIA_RangeValueMaximumPropertyId, ValueKind::Double, L"RangeValue.Maximum" },
            { xa::RangeValuePatternIdentifiers::MinimumProperty, UIA_RangeValueMinimumPropertyId, ValueKind::Double, L"RangeValue.Minimum" },
            { xa::RangeValuePatternIdentifiers::SmallChangeProperty, UIA_RangeValueSmallChangePropertyId, ValueKind::Double, L"RangeValue.SmallChange" },
            { xa::RangeValuePatternIdentifiers::ValueProperty, UIA_RangeValueValuePropertyId, ValueKind::Double, L"RangeValue.Value" },
            { xa::ScrollPatternIdentifiers::HorizontallyScrollableProperty, UIA_ScrollHorizontallyScrollablePropertyId, ValueKind::Bool, L"Scroll.HorizontallyScrollable" },
            { xa::ScrollPatternIdentifiers::HorizontalScrollPercentProperty, UIA_ScrollHorizontalScrollPercentPropertyId, ValueKind::Double, L"Scroll.HorizontalScrollPercent" },
            { xa::ScrollPatternIdentifiers::HorizontalViewSizeProperty, UIA_ScrollHorizontalViewSizePropertyId, ValueKind::Double, L"Scroll.HorizontalViewSize" },
            { xa::ScrollPatternIdentifiers::VerticallyScrollableProperty, UIA_ScrollVerticallyScrollablePropertyId, ValueKind::Bool, L"Scroll.VerticallyScrollable" },
            { xa::ScrollPatternIdentifiers::VerticalScrollPercentProperty, UIA_ScrollVerticalScrollPercentPropertyId, ValueKind::Double, L"Scroll.VerticalScrollPercent" },
            { xa::ScrollPatternIdentifiers::VerticalViewSizeProperty, UIA_ScrollVerticalViewSizePropertyId, ValueKind::Double, L"Scroll.VerticalViewSize" },
            { xa::SelectionItemPatternIdentifiers::IsSelectedProperty, UIA_SelectionItemIsSelectedPropertyId, ValueKind::Bool, L"SelectionItem.IsSelected" },
            { xa::SelectionItemPatternIdentifiers::SelectionContainerProperty, UIA_SelectionItemSelectionContainerPropertyId, ValueKind::None, L"SelectionItem.SelectionContainer" },
            { xa::SelectionPatternIdentifiers::CanSelectMultipleProperty, UIA_SelectionCanSelectMultiplePropertyId, ValueKind::Bool, L"Selection.CanSelectMultiple" },
            { xa::SelectionPatternIdentifiers::IsSelectionRequiredProperty, UIA_SelectionIsSelectionRequiredPropertyId, ValueKind::Bool, L"Selection.IsSelectionRequired" },
            { xa::SelectionPatternIdentifiers::SelectionProperty, UIA_SelectionSelectionPropertyId, ValueKind::None, L"Selection.Selection" },
            { xa::TableItemPatternIdentifiers::ColumnHeaderItemsProperty, UIA_TableItemColumnHeaderItemsPropertyId, ValueKind::None, L"TableItem.ColumnHeaderItems" },
            { xa::TableItemPatternIdentifiers::RowHeaderItemsProperty, UIA_TableItemRowHeaderItemsPropertyId, ValueKind::None, L"TableItem.RowHeaderItems" },
            { xa::TablePatternIdentifiers::ColumnHeadersProperty, UIA_TableColumnHeadersPropertyId, ValueKind::None, L"Table.ColumnHeaders" },
            { xa::TablePatternIdentifiers::RowHeadersProperty, UIA_TableRowHeadersPropertyId, ValueKind::None, L"Table.RowHeaders" },
            { xa::TablePatternIdentifiers::RowOrColumnMajorProperty, UIA_TableRowOrColumnMajorPropertyId, ValueKind::Enum, L"Table.RowOrColumnMajor", static_cast<Platform::Object^>(xa::RowOrColumnMajor::ColumnMajor), 1 },
            { xa::TogglePatternIdentifiers::ToggleStateProperty, UIA_ToggleToggleStatePropertyId, ValueKind::Enum, L"Toggle.ToggleState", static_cast<Platform::Object^>(xa::ToggleState::On), 1 },
            { xa::TransformPatternIdentifiers::CanMoveProperty, UIA_TransformCanMovePropertyId, ValueKind::Bool, L"Transform.CanMove" },
            { xa::TransformPatternIdentifiers::CanResizeProperty, UIA_TransformCanResizePropertyId, ValueKind::Bool, L"Transform.CanResize" },
            { xa::TransformPatternIdentifiers::CanRotateProperty, UIA_TransformCanRotatePropertyId, ValueKind::Bool, L"Transform.CanRotate" },
            { xa::ValuePatternIdentifiers::IsReadOnlyProperty, UIA_ValueIsReadOnlyPropertyId, ValueKind::Bool, L"Value.IsReadOnly" },
            { xa::ValuePatternIdentifiers::ValueProperty, UIA_ValueValuePropertyId, ValueKind::String, L"Value.Value" },
            { xa::WindowPatternIdentifiers::CanMaximizeProperty, UIA_WindowCanMaximizePropertyId, ValueKind::Bool, L"Window.CanMaximize" },
            { xa::WindowPatternIdentifiers::CanMinimizeProperty, UIA_WindowCanMinimizePropertyId, ValueKind::Bool, L"Window.CanMinimize" },
            { xa::WindowPatternIdentifiers::IsModalProperty, UIA_WindowIsModalPropertyId, ValueKind::Bool, L"Window.IsModal" },
            { xa::WindowPatternIdentifiers::IsTopmostProperty, UIA_WindowIsTopmostPropertyId, ValueKind::Bool, L"Window.IsTopmost" },
            { xa::WindowPatternIdentifiers::WindowInteractionStateProperty, UIA_WindowWindowInteractionStatePropertyId, ValueKind::Enum, L"Window.WindowInteractionState", static_cast<Platform::Object^>(xa::WindowInteractionState::ReadyForUserInteraction), 2 },
            { xa::WindowPatternIdentifiers::WindowVisualStateProperty, UIA_WindowWindowVisualStatePropertyId, ValueKind::Enum, L"Window.WindowVisualState", static_cast<Platform::Object^>(xa::WindowVisualState::Maximized), 1 },
            { xa::TransformPattern2Identifiers::CanZoomProperty, UIA_Transform2CanZoomPropertyId, ValueKind::Bool, L"Transform2.CanZoom" },
            // ZoomLevel is raised with a Single value (and an empty value) to cover single-precision payloads.
            { xa::TransformPattern2Identifiers::ZoomLevelProperty, UIA_Transform2ZoomLevelPropertyId, ValueKind::Float, L"Transform2.ZoomLevel" },
            { xa::TransformPattern2Identifiers::MaxZoomProperty, UIA_Transform2ZoomMaximumPropertyId, ValueKind::Double, L"Transform2.MaxZoom" },
            { xa::TransformPattern2Identifiers::MinZoomProperty, UIA_Transform2ZoomMinimumPropertyId, ValueKind::Double, L"Transform2.MinZoom" },
            { xa::SpreadsheetItemPatternIdentifiers::FormulaProperty, UIA_SpreadsheetItemFormulaPropertyId, ValueKind::String, L"SpreadsheetItem.Formula" },
            { xa::StylesPatternIdentifiers::ExtendedPropertiesProperty, UIA_StylesExtendedPropertiesPropertyId, ValueKind::String, L"Styles.ExtendedProperties" },
            { xa::StylesPatternIdentifiers::FillColorProperty, UIA_StylesFillColorPropertyId, ValueKind::PlainInt, L"Styles.FillColor" },
            { xa::StylesPatternIdentifiers::FillPatternColorProperty, UIA_StylesFillPatternColorPropertyId, ValueKind::PlainInt, L"Styles.FillPatternColor" },
            { xa::StylesPatternIdentifiers::FillPatternStyleProperty, UIA_StylesFillPatternStylePropertyId, ValueKind::String, L"Styles.FillPatternStyle" },
            { xa::StylesPatternIdentifiers::ShapeProperty, UIA_StylesShapePropertyId, ValueKind::String, L"Styles.Shape" },
            { xa::StylesPatternIdentifiers::StyleIdProperty, UIA_StylesStyleIdPropertyId, ValueKind::PlainInt, L"Styles.StyleId" },
            { xa::StylesPatternIdentifiers::StyleNameProperty, UIA_StylesStyleNamePropertyId, ValueKind::String, L"Styles.StyleName" },
        };
        return cases;
    }

    // The distinct new value used for the case at the given index.
    Platform::Object^ MakeNewValue(const PropertyCase& propertyCase, size_t index)
    {
        switch (propertyCase.kind)
        {
        case ValueKind::Bool: return PropertyValue::CreateBoolean(true);
        case ValueKind::Enum: return propertyCase.enumValue;
        case ValueKind::PlainInt: return PropertyValue::CreateInt32(1000 + static_cast<int>(index));
        case ValueKind::Double: return PropertyValue::CreateDouble(static_cast<double>(index) + 0.5);
        case ValueKind::Float: return PropertyValue::CreateSingle(2.5f);
        case ValueKind::String: return ref new Platform::String((L"Value" + std::to_wstring(index)).c_str());
        default: return MakeEmptyValue();
        }
    }

    Platform::Object^ MakeOldValue(ValueKind kind)
    {
        switch (kind)
        {
        case ValueKind::Bool: return PropertyValue::CreateBoolean(false);
        case ValueKind::PlainInt: return PropertyValue::CreateInt32(1);
        case ValueKind::Double: return PropertyValue::CreateDouble(0.25);
        case ValueKind::Float: return PropertyValue::CreateSingle(1.25f);
        case ValueKind::String: return L"Old";
        default: return MakeEmptyValue();
        }
    }

    // Checks the new value that the UIA client received for one case.
    void VerifyDeliveredValue(const PropertyCase& propertyCase, size_t index, const UiaEventRecord& record)
    {
        switch (propertyCase.kind)
        {
        case ValueKind::Bool:
            VERIFY_ARE_EQUAL(static_cast<int>(VT_BOOL), static_cast<int>(record.valueType));
            VERIFY_ARE_EQUAL(1.0, record.number);
            break;
        case ValueKind::Enum:
            VERIFY_ARE_EQUAL(static_cast<int>(VT_I4), static_cast<int>(record.valueType));
            VERIFY_ARE_EQUAL(static_cast<double>(propertyCase.enumNumber), record.number);
            break;
        case ValueKind::PlainInt:
            // Either the change raised with the empty value, or the one raised with the Int32 value.
            if (record.valueType != VT_EMPTY)
            {
                VERIFY_IS_TRUE(record.valueType == VT_I4 || record.valueType == VT_INT);
                VERIFY_ARE_EQUAL(static_cast<double>(1000 + static_cast<int>(index)), record.number);
            }
            break;
        case ValueKind::Double:
            VERIFY_ARE_EQUAL(static_cast<int>(VT_R8), static_cast<int>(record.valueType));
            VERIFY_ARE_EQUAL(static_cast<double>(index) + 0.5, record.number);
            break;
        case ValueKind::Float:
            // Either the change raised with the empty value, or the one raised with the Single value.
            if (record.valueType != VT_EMPTY)
            {
                VERIFY_IS_TRUE(record.valueType == VT_R4 || record.valueType == VT_R8);
                VERIFY_ARE_EQUAL(2.5, record.number);
            }
            break;
        case ValueKind::String:
            VERIFY_ARE_EQUAL(static_cast<int>(VT_BSTR), static_cast<int>(record.valueType));
            VerifyTextEquals((L"Value" + std::to_wstring(index)).c_str(), record.text);
            break;
        default:
            VERIFY_ARE_EQUAL(static_cast<int>(VT_EMPTY), static_cast<int>(record.valueType));
            break;
        }
    }

    // CUIAWindow::CValueToVariant converts Int32 values to VT_INT and Single values to VT_R4, while UIA expects VT_I4 and
    // VT_R8 for these properties, so changes raised with such values do not reach clients. Each of these properties is
    // therefore raised twice: once with its Int32 or Single value (not required; checked when delivered) and once with an
    // empty value, whose delivery as VT_EMPTY under the documented UIA id is required. Once CValueToVariant produces
    // VT_I4 and VT_R8, delivery of the typed values can be required as well.
    bool IsRaisedWithEmptyValueToo(ValueKind kind)
    {
        return kind == ValueKind::PlainInt || kind == ValueKind::Float;
    }

    // Whether a delivery of the property satisfies the requirement: for properties also raised with an empty value, the
    // required delivery is the empty one.
    bool IsRequiredDelivery(const PropertyCase& propertyCase, const UiaEventRecord& record)
    {
        return !IsRaisedWithEmptyValueToo(propertyCase.kind) || record.valueType == VT_EMPTY;
    }

    const std::chrono::milliseconds c_eventTimeout(15000);

    // The AutomationId of the Button that raises the change of the case at the given index.
    std::wstring CaseSenderId(size_t index)
    {
        return L"Prop" + std::to_wstring(index);
    }

    // Shared scene: one Button whose peer raises the property changes, and a UIA client subscribed to the given
    // properties of that Button.
    struct PropertyChangeScene
    {
        xaml_controls::Button^ button = nullptr;
        wrl::ComPtr<IUIAutomation> automation;
        wrl::ComPtr<RecordingUiaEventHandler> handler = RecordingUiaEventHandler::Create();

        bool Setup(const std::vector<PROPERTYID>& propertyIds)
        {
            RunOnUIThread([&]()
            {
                button = ref new xaml_controls::Button();
                button->Content = L"Property source";
                xaml_automation::AutomationProperties::SetAutomationId(button, L"PropertySource");
                TestServices::WindowHelper->WindowContent = button;
            });
            TestServices::WindowHelper->WaitForIdle();

            bool subscribed = false;
            UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
            {
                automation = CreateUiaClient();
                auto host = GetHostElement(automation.Get());
                auto element = FindByAutomationId(automation.Get(), host.Get(), L"PropertySource");
                VERIFY_IS_NOT_NULL(element.Get());
                if (!element)
                {
                    return;
                }
                auto cacheRequest = CreateAutomationIdCacheRequest(automation.Get());
                std::vector<PROPERTYID> ids(propertyIds);
                VERIFY_SUCCEEDED(automation->AddPropertyChangedEventHandlerNativeArray(element.Get(), TreeScope_Element, cacheRequest.Get(), handler.Get(), ids.data(), static_cast<int>(ids.size())));
                subscribed = true;
            });
            TestServices::WindowHelper->WaitForIdle();
            return subscribed;
        }

        // One sender Button per AutomationId instead of the single Button, and a UIA client subscribed to the given
        // properties on the host element for its whole subtree.
        std::vector<xaml_controls::Button^> senders;

        bool SetupSenders(const std::vector<std::wstring>& senderIds, const std::vector<PROPERTYID>& propertyIds)
        {
            RunOnUIThread([&]()
            {
                senders = CreateSenderButtons(senderIds);
            });
            TestServices::WindowHelper->WaitForIdle();

            bool subscribed = false;
            UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
            {
                automation = CreateUiaClient();
                auto host = GetHostElement(automation.Get());
                if (!host)
                {
                    return;
                }
                auto cacheRequest = CreateAutomationIdCacheRequest(automation.Get());
                std::vector<PROPERTYID> ids(propertyIds);
                VERIFY_SUCCEEDED(automation->AddPropertyChangedEventHandlerNativeArray(host.Get(), TreeScope_Subtree, cacheRequest.Get(), handler.Get(), ids.data(), static_cast<int>(ids.size())));
                subscribed = true;
            });
            TestServices::WindowHelper->WaitForIdle();
            return subscribed;
        }

        void Release()
        {
            UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
            {
                if (automation)
                {
                    automation->RemoveAllEventHandlers();
                }
                automation = nullptr;
            });
            RunOnUIThread([&]()
            {
                button = nullptr;
                senders.clear();
            });
        }
    };

    // Reads both identifiers in the given order, changes both properties, and checks that each change reaches the client
    // under its own UIA id. The identifiers live as long as the process. This class runs each test in its own process, so
    // the order given here is the order in which they are created.
    void VerifyItemStatusAndIsRequiredForFormChanges(bool readItemStatusFirst)
    {
        TestCleanupWrapper cleanup;
        PropertyChangeScene scene;
        auto release = wil::scope_exit([&]() { scene.Release(); });

        if (!scene.Setup({ UIA_ItemStatusPropertyId, UIA_IsRequiredForFormPropertyId }))
        {
            return;
        }

        bool sameIdentifier = true;
        RunOnUIThread([&]()
        {
            using E = xa::AutomationElementIdentifiers;
            xa::AutomationProperty^ itemStatus = nullptr;
            xa::AutomationProperty^ isRequiredForForm = nullptr;
            if (readItemStatusFirst)
            {
                itemStatus = E::ItemStatusProperty;
                isRequiredForForm = E::IsRequiredForFormProperty;
            }
            else
            {
                isRequiredForForm = E::IsRequiredForFormProperty;
                itemStatus = E::ItemStatusProperty;
            }
            sameIdentifier = AreSameObject(itemStatus, isRequiredForForm);

            auto peer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(scene.button);
            VERIFY_IS_NOT_NULL(peer);
            if (peer)
            {
                peer->RaisePropertyChangedEvent(itemStatus, L"Old", L"Busy");
                peer->RaisePropertyChangedEvent(isRequiredForForm, PropertyValue::CreateBoolean(false), PropertyValue::CreateBoolean(true));
            }
        });

        auto handler = scene.handler;
        handler->WaitFor([](const std::vector<UiaEventRecord>& records)
        {
            return HasEvent(records, UiaEventKind::PropertyChanged, UIA_ItemStatusPropertyId, L"PropertySource") &&
                HasEvent(records, UiaEventKind::PropertyChanged, UIA_IsRequiredForFormPropertyId, L"PropertySource");
        }, c_eventTimeout);

        const auto records = handler->Snapshot();
        for (const auto& record : records)
        {
            LOG_OUTPUT(L"UIA property %d changed, new value type %d.", static_cast<int>(record.propertyId), static_cast<int>(record.valueType));
        }
        VERIFY_IS_TRUE(HasEvent(records, UiaEventKind::PropertyChanged, UIA_ItemStatusPropertyId, L"PropertySource"), L"The ItemStatus change reaches the client as ItemStatus");
        VERIFY_IS_TRUE(HasEvent(records, UiaEventKind::PropertyChanged, UIA_IsRequiredForFormPropertyId, L"PropertySource"), L"The IsRequiredForForm change reaches the client as IsRequiredForForm");
        for (const auto& record : records)
        {
            if (record.propertyId == UIA_ItemStatusPropertyId)
            {
                VERIFY_ARE_EQUAL(static_cast<int>(VT_BSTR), static_cast<int>(record.valueType));
                VerifyTextEquals(L"Busy", record.text);
            }
            else
            {
                VERIFY_ARE_EQUAL(static_cast<int>(UIA_IsRequiredForFormPropertyId), static_cast<int>(record.propertyId));
                VERIFY_ARE_EQUAL(static_cast<int>(VT_BOOL), static_cast<int>(record.valueType));
                VERIFY_ARE_EQUAL(1.0, record.number);
            }
        }
        VERIFY_IS_FALSE(sameIdentifier, L"ItemStatusProperty and IsRequiredForFormProperty are different identifiers");
    }
}

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Automation { namespace Provider {

    bool UIAPropertyIdMappingIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool UIAPropertyIdMappingIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool UIAPropertyIdMappingIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void UIAPropertyIdMappingIntegrationTests::VerifyPropertyChangedEventsCarryMappedUiaPropertyIds()
    {
        TestCleanupWrapper cleanup;
        PropertyChangeScene scene;
        auto release = wil::scope_exit([&]() { scene.Release(); });

        std::vector<PropertyCase> cases;
        std::vector<PROPERTYID> propertyIds;
        std::vector<std::wstring> senderIds;
        std::vector<std::pair<size_t, bool>> requiredDeliveries; // Case index, and whether the delivery must be VT_EMPTY.
        RunOnUIThread([&]()
        {
            cases = GetMappedPropertyCases();
            for (size_t i = 0; i < cases.size(); ++i)
            {
                VERIFY_IS_NOT_NULL(cases[i].property);
                propertyIds.push_back(cases[i].uiaProperty);
                senderIds.push_back(CaseSenderId(i));
                requiredDeliveries.emplace_back(i, IsRaisedWithEmptyValueToo(cases[i].kind));
            }
        });
        LOG_OUTPUT(L"Raising %u property changes, each from its own sender.", static_cast<unsigned int>(cases.size()));
        // Several cases raise the same payload (true, an empty value, an enum value 1). Raising each case from its own
        // Button ties every delivered change to the XAML property that raised it, so a property reported under the UIA
        // id of another one fails even when their payloads are identical.
        if (!scene.SetupSenders(senderIds, propertyIds))
        {
            return;
        }

        RunOnUIThread([&]()
        {
            for (size_t i = 0; i < cases.size(); ++i)
            {
                auto peer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(scene.senders[i]);
                VERIFY_IS_NOT_NULL(peer);
                if (!peer)
                {
                    continue;
                }
                peer->RaisePropertyChangedEvent(cases[i].property, MakeOldValue(cases[i].kind), MakeNewValue(cases[i], i));
                if (IsRaisedWithEmptyValueToo(cases[i].kind))
                {
                    peer->RaisePropertyChangedEvent(cases[i].property, MakeEmptyValue(), MakeEmptyValue());
                }
            }
        });

        auto handler = scene.handler;
        const bool allReceived = handler->WaitFor([&cases, &requiredDeliveries](const std::vector<UiaEventRecord>& records)
        {
            for (const auto& required : requiredDeliveries)
            {
                const auto senderId = CaseSenderId(required.first);
                bool found = false;
                for (const auto& record : records)
                {
                    found = found || (record.kind == UiaEventKind::PropertyChanged && record.propertyId == cases[required.first].uiaProperty &&
                        record.senderAutomationId == senderId && (!required.second || record.valueType == VT_EMPTY));
                }
                if (!found)
                {
                    return false;
                }
            }
            return true;
        }, c_eventTimeout);

        const auto records = handler->Snapshot();
        // Log every outcome before checking, so one run shows all properties.
        std::vector<std::vector<UiaEventRecord>> fromSenders(cases.size());
        std::vector<size_t> requiredCounts(cases.size(), 0);
        for (size_t i = 0; i < cases.size(); ++i)
        {
            fromSenders[i] = RecordsFromSender(records, CaseSenderId(i));
            for (const auto& record : fromSenders[i])
            {
                if (record.kind == UiaEventKind::PropertyChanged && record.propertyId == cases[i].uiaProperty && IsRequiredDelivery(cases[i], record))
                {
                    ++requiredCounts[i];
                }
            }
            LOG_OUTPUT(L"%s: %u event(s) from its sender (expected UIA property %d), %u of them the required delivery.", cases[i].name,
                static_cast<unsigned int>(fromSenders[i].size()), static_cast<int>(cases[i].uiaProperty), static_cast<unsigned int>(requiredCounts[i]));
        }
        for (size_t i = 0; i < cases.size(); ++i)
        {
            LOG_OUTPUT(L"Checking %s.", cases[i].name);
            // The test host may deliver one in-proc UIA event more than once, so at least one required delivery is
            // expected from the case's sender. UIA may drop a change whose value does not have the type of the UIA property,
            // so a change raised under the id of another property can be missing here instead of arriving with that id.
            VERIFY_IS_GREATER_THAN_OR_EQUAL(static_cast<unsigned int>(requiredCounts[i]), 1u,
                WEX::Common::String().Format(L"%s changes reach the client as UIA property %d", cases[i].name, static_cast<int>(cases[i].uiaProperty)));
            // Every change delivered from the case's sender carries the documented UIA id of the case and a value
            // raised for it.
            for (const auto& record : fromSenders[i])
            {
                if (record.kind != UiaEventKind::PropertyChanged || record.propertyId != cases[i].uiaProperty)
                {
                    LOG_OUTPUT(L"%s was reported as UIA property %d.", cases[i].name, static_cast<int>(record.propertyId));
                }
                VERIFY_ARE_EQUAL(static_cast<int>(UiaEventKind::PropertyChanged), static_cast<int>(record.kind));
                VERIFY_ARE_EQUAL(static_cast<int>(cases[i].uiaProperty), static_cast<int>(record.propertyId));
                VerifyDeliveredValue(cases[i], i, record);
            }
        }
        VERIFY_IS_TRUE(allReceived);
    }

    void UIAPropertyIdMappingIntegrationTests::VerifyItemStatusAndIsRequiredForFormWhenItemStatusIsReadFirst()
    {
        VerifyItemStatusAndIsRequiredForFormChanges(true /*readItemStatusFirst*/);
    }

    void UIAPropertyIdMappingIntegrationTests::VerifyItemStatusAndIsRequiredForFormWhenIsRequiredForFormIsReadFirst()
    {
        VerifyItemStatusAndIsRequiredForFormChanges(false /*readItemStatusFirst*/);
    }

    void UIAPropertyIdMappingIntegrationTests::VerifyAnnotationsPropertyChangedRaisesAnnotationTypesAndObjects()
    {
        TestCleanupWrapper cleanup;
        PropertyChangeScene scene;
        auto release = wil::scope_exit([&]() { scene.Release(); });

        if (!scene.Setup({ UIA_AnnotationTypesPropertyId, UIA_AnnotationObjectsPropertyId }))
        {
            return;
        }

        RunOnUIThread([&]()
        {
            auto peer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(scene.button);
            VERIFY_IS_NOT_NULL(peer);
            if (peer)
            {
                // The element goes from no annotations to no annotations (empty values); both UIA annotation properties are reported.
                peer->RaisePropertyChangedEvent(xaml_automation::AutomationElementIdentifiers::AnnotationsProperty, MakeEmptyValue(), MakeEmptyValue());
            }
        });

        auto handler = scene.handler;
        const bool received = handler->WaitFor([](const std::vector<UiaEventRecord>& records)
        {
            return HasEvent(records, UiaEventKind::PropertyChanged, UIA_AnnotationTypesPropertyId, L"PropertySource") &&
                HasEvent(records, UiaEventKind::PropertyChanged, UIA_AnnotationObjectsPropertyId, L"PropertySource");
        }, c_eventTimeout);
        VERIFY_IS_TRUE(received);

        const auto records = handler->Snapshot();
        // The test host may deliver one in-proc UIA event more than once; every delivered event is one of the two
        // annotation properties, from the element, with no value.
        VERIFY_IS_GREATER_THAN_OR_EQUAL(static_cast<unsigned int>(records.size()), 2u);
        for (const auto& record : records)
        {
            LOG_OUTPUT(L"UIA property %d changed, new value type %d.", static_cast<int>(record.propertyId), static_cast<int>(record.valueType));
            VERIFY_IS_TRUE(record.propertyId == UIA_AnnotationTypesPropertyId || record.propertyId == UIA_AnnotationObjectsPropertyId);
            VerifyTextEquals(L"PropertySource", record.senderAutomationId);
            VERIFY_ARE_EQUAL(static_cast<int>(VT_EMPTY), static_cast<int>(record.valueType));
        }
    }

    void UIAPropertyIdMappingIntegrationTests::VerifyPropertyChangesWithoutUiaValueDoNotBreakLaterEvents()
    {
        TestCleanupWrapper cleanup;
        PropertyChangeScene scene;
        auto release = wil::scope_exit([&]() { scene.Release(); });

        if (!scene.Setup({ UIA_NamePropertyId, UIA_ItemStatusPropertyId, UIA_HelpTextPropertyId }))
        {
            return;
        }

        RunOnUIThread([&]()
        {
            auto peer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(scene.button);
            VERIFY_IS_NOT_NULL(peer);
            if (!peer)
            {
                return;
            }
            using E = xaml_automation::AutomationElementIdentifiers;

            // A Point cannot be expressed as a UIA property value, so the change cannot be reported as a Name change.
            VERIFY_ARE_EQUAL(S_OK, CaptureHResult([&]()
            {
                peer->RaisePropertyChangedEvent(E::NameProperty, MakeEmptyValue(), PropertyValue::CreatePoint(::Windows::Foundation::Point(1, 2)));
            }));

            // XAML forwards no UIA property id for changes of the heading level, landmark type and localized landmark type.
            // Raising them, or the content/control view flags, must not throw.
            VERIFY_ARE_EQUAL(S_OK, CaptureHResult([&]() { peer->RaisePropertyChangedEvent(E::HeadingLevelProperty, PropertyValue::CreateInt32(0), PropertyValue::CreateInt32(2)); }));
            VERIFY_ARE_EQUAL(S_OK, CaptureHResult([&]() { peer->RaisePropertyChangedEvent(E::LandmarkTypeProperty, PropertyValue::CreateInt32(0), PropertyValue::CreateInt32(3)); }));
            VERIFY_ARE_EQUAL(S_OK, CaptureHResult([&]() { peer->RaisePropertyChangedEvent(E::LocalizedLandmarkTypeProperty, MakeEmptyValue(), L"Region"); }));
            VERIFY_ARE_EQUAL(S_OK, CaptureHResult([&]() { peer->RaisePropertyChangedEvent(E::IsContentElementProperty, PropertyValue::CreateBoolean(true), PropertyValue::CreateBoolean(false)); }));
            VERIFY_ARE_EQUAL(S_OK, CaptureHResult([&]() { peer->RaisePropertyChangedEvent(E::IsControlElementProperty, PropertyValue::CreateBoolean(true), PropertyValue::CreateBoolean(false)); }));

            // A regular change raised afterwards is still delivered.
            peer->RaisePropertyChangedEvent(E::ItemStatusProperty, L"Before", L"Sentinel");
            peer->RaisePropertyChangedEvent(E::HelpTextProperty, MakeEmptyValue(), L"Help");
        });

        auto handler = scene.handler;
        const bool received = handler->WaitFor([](const std::vector<UiaEventRecord>& records)
        {
            return HasEvent(records, UiaEventKind::PropertyChanged, UIA_ItemStatusPropertyId, L"PropertySource") &&
                HasEvent(records, UiaEventKind::PropertyChanged, UIA_HelpTextPropertyId, L"PropertySource");
        }, c_eventTimeout);
        VERIFY_IS_TRUE(received);

        const auto records = handler->Snapshot();
        const auto* sentinel = FindLastPropertyEvent(records, UIA_ItemStatusPropertyId, L"PropertySource");
        VERIFY_IS_NOT_NULL(sentinel);
        if (sentinel != nullptr)
        {
            VerifyTextEquals(L"Sentinel", sentinel->text);
        }
        const auto* help = FindLastPropertyEvent(records, UIA_HelpTextPropertyId, L"PropertySource");
        VERIFY_IS_NOT_NULL(help);
        if (help != nullptr)
        {
            VerifyTextEquals(L"Help", help->text);
        }
        // Events are delivered in the order they were raised; the Point change came first and was not reported as a
        // Name change with some other value.
        VERIFY_IS_NULL(FindLastPropertyEvent(records, UIA_NamePropertyId, nullptr));
    }

    void UIAPropertyIdMappingIntegrationTests::VerifyControlTypeIdForEveryAutomationControlType()
    {
        TestCleanupWrapper cleanup;
        using ACT = xaml_automation_peers::AutomationControlType;
        PropertyIdMappingMocks::ControlTypeSwitchHost^ host = nullptr;
        auto release = wil::scope_exit([&]()
        {
            RunOnUIThread([&]() { host = nullptr; });
        });

        struct ControlTypeCase
        {
            ACT xamlType;
            CONTROLTYPEID uiaType;
            const wchar_t* name;
        };
        const ControlTypeCase cases[] =
        {
            { ACT::Button, UIA_ButtonControlTypeId, L"Button" },
            { ACT::Calendar, UIA_CalendarControlTypeId, L"Calendar" },
            { ACT::CheckBox, UIA_CheckBoxControlTypeId, L"CheckBox" },
            { ACT::ComboBox, UIA_ComboBoxControlTypeId, L"ComboBox" },
            { ACT::Edit, UIA_EditControlTypeId, L"Edit" },
            { ACT::Hyperlink, UIA_HyperlinkControlTypeId, L"Hyperlink" },
            { ACT::Image, UIA_ImageControlTypeId, L"Image" },
            { ACT::ListItem, UIA_ListItemControlTypeId, L"ListItem" },
            { ACT::List, UIA_ListControlTypeId, L"List" },
            { ACT::Menu, UIA_MenuControlTypeId, L"Menu" },
            { ACT::MenuBar, UIA_MenuBarControlTypeId, L"MenuBar" },
            { ACT::MenuItem, UIA_MenuItemControlTypeId, L"MenuItem" },
            { ACT::ProgressBar, UIA_ProgressBarControlTypeId, L"ProgressBar" },
            { ACT::RadioButton, UIA_RadioButtonControlTypeId, L"RadioButton" },
            { ACT::ScrollBar, UIA_ScrollBarControlTypeId, L"ScrollBar" },
            { ACT::Slider, UIA_SliderControlTypeId, L"Slider" },
            { ACT::Spinner, UIA_SpinnerControlTypeId, L"Spinner" },
            { ACT::StatusBar, UIA_StatusBarControlTypeId, L"StatusBar" },
            { ACT::Tab, UIA_TabControlTypeId, L"Tab" },
            { ACT::TabItem, UIA_TabItemControlTypeId, L"TabItem" },
            { ACT::Text, UIA_TextControlTypeId, L"Text" },
            { ACT::ToolBar, UIA_ToolBarControlTypeId, L"ToolBar" },
            { ACT::ToolTip, UIA_ToolTipControlTypeId, L"ToolTip" },
            { ACT::Tree, UIA_TreeControlTypeId, L"Tree" },
            { ACT::TreeItem, UIA_TreeItemControlTypeId, L"TreeItem" },
            { ACT::Custom, UIA_CustomControlTypeId, L"Custom" },
            { ACT::Group, UIA_GroupControlTypeId, L"Group" },
            { ACT::Thumb, UIA_ThumbControlTypeId, L"Thumb" },
            { ACT::DataGrid, UIA_DataGridControlTypeId, L"DataGrid" },
            { ACT::DataItem, UIA_DataItemControlTypeId, L"DataItem" },
            { ACT::Document, UIA_DocumentControlTypeId, L"Document" },
            { ACT::SplitButton, UIA_SplitButtonControlTypeId, L"SplitButton" },
            { ACT::Window, UIA_WindowControlTypeId, L"Window" },
            { ACT::Pane, UIA_PaneControlTypeId, L"Pane" },
            { ACT::Header, UIA_HeaderControlTypeId, L"Header" },
            { ACT::HeaderItem, UIA_HeaderItemControlTypeId, L"HeaderItem" },
            { ACT::Table, UIA_TableControlTypeId, L"Table" },
            { ACT::TitleBar, UIA_TitleBarControlTypeId, L"TitleBar" },
            { ACT::Separator, UIA_SeparatorControlTypeId, L"Separator" },
            { ACT::SemanticZoom, UIA_SemanticZoomControlTypeId, L"SemanticZoom" },
            { ACT::AppBar, UIA_AppBarControlTypeId, L"AppBar" },
        };

        RunOnUIThread([&]()
        {
            host = ref new PropertyIdMappingMocks::ControlTypeSwitchHost();
            host->Content = L"Control type host";
            xaml_automation::AutomationProperties::SetAutomationId(host, L"ControlTypeHost");
            // App-defined types cannot be the window content of the test host, so the host is placed in a Grid.
            auto root = ref new xaml_controls::Grid();
            root->Children->Append(host);
            TestServices::WindowHelper->WindowContent = root;
        });
        TestServices::WindowHelper->WaitForIdle();

        auto setControlType = [&](ACT type)
        {
            RunOnUIThread([&]()
            {
                auto peer = dynamic_cast<PropertyIdMappingMocks::ControlTypeSwitchPeer^>(xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(host));
                VERIFY_IS_NOT_NULL(peer);
                if (peer)
                {
                    peer->m_controlType = type;
                }
            });
        };

        UIAutomationHelper::RunOnCorrectThreadForUIA([&]()
        {
            auto automation = CreateUiaClient();
            auto hostElement = GetHostElement(automation.Get());
            auto element = FindByAutomationId(automation.Get(), hostElement.Get(), L"ControlTypeHost");
            VERIFY_IS_NOT_NULL(element.Get());
            if (!element)
            {
                return;
            }

            for (const auto& controlTypeCase : cases)
            {
                setControlType(controlTypeCase.xamlType);
                CONTROLTYPEID controlType = 0;
                VERIFY_SUCCEEDED(element->get_CurrentControlType(&controlType));
                LOG_OUTPUT(L"%s is reported as UIA control type %d (expected %d).", controlTypeCase.name, static_cast<int>(controlType), static_cast<int>(controlTypeCase.uiaType));
                VERIFY_ARE_EQUAL(static_cast<int>(controlTypeCase.uiaType), static_cast<int>(controlType));
            }

            // UIA has no FlipView control type. Reading the control type of a peer that reports FlipView must still
            // succeed and must not report it as one of the other control types above.
            setControlType(ACT::FlipView);
            CONTROLTYPEID flipViewType = 0;
            const HRESULT flipViewResult = element->get_CurrentControlType(&flipViewType);
            LOG_OUTPUT(L"FlipView is reported as UIA control type %d (hr 0x%08x).", static_cast<int>(flipViewType), static_cast<unsigned int>(flipViewResult));
            VERIFY_SUCCEEDED(flipViewResult);
            for (const auto& controlTypeCase : cases)
            {
                if (controlTypeCase.xamlType != ACT::Custom)
                {
                    VERIFY_ARE_NOT_EQUAL(static_cast<int>(controlTypeCase.uiaType), static_cast<int>(flipViewType));
                }
            }
        });
    }

} } } } } }
