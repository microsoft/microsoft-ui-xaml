// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "EnumBoxingIntegrationTests.h"

#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <DisableErrorReportingScopeGuard.h>
#include <functional>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Framework { namespace PropertySystem {

    namespace
    {
        // An enum type known to XAML, with the first and last entries of its XAML member table.
        struct EnumCase
        {
            const wchar_t* typeName;
            const wchar_t* firstMember;
            UINT32 firstValue;
            const wchar_t* lastMember;
            UINT32 lastValue;
        };
        // Microsoft.UI.Xaml.Media(.Animation/.Imaging) and Windows.Media enum types.
        const EnumCase c_mediaAndAnimationEnums[] =
        {
            { L"Microsoft.UI.Xaml.Media.AlignmentX", L"Left", 0u, L"Right", 2u },
            { L"Microsoft.UI.Xaml.Media.AlignmentY", L"Top", 0u, L"Bottom", 2u },
            { L"Microsoft.UI.Xaml.Media.Animation.ClockState", L"Active", 0u, L"NotStarted", 3u },
            { L"Microsoft.UI.Xaml.Media.Animation.ConnectedAnimationComponent", L"OffsetX", 0u, L"Scale", 3u },
            { L"Microsoft.UI.Xaml.Media.Animation.EasingMode", L"EaseOut", 0u, L"EaseInOut", 2u },
            { L"Microsoft.UI.Xaml.Media.Animation.FillBehavior", L"HoldEnd", 0u, L"Stop", 1u },
            { L"Microsoft.UI.Xaml.Media.ColorInterpolationMode", L"ScRgbLinearInterpolation", 0u, L"SRgbLinearInterpolation", 1u },
            { L"Microsoft.UI.Xaml.Media.FillRule", L"EvenOdd", 0u, L"Nonzero", 1u },
            { L"Microsoft.UI.Xaml.Media.GradientSpreadMethod", L"Pad", 0u, L"Repeat", 2u },
            { L"Microsoft.UI.Xaml.Media.Imaging.BitmapCreateOptions", L"None", 0u, L"IgnoreImageCache", 8u },
            { L"Microsoft.UI.Xaml.Media.Imaging.DecodePixelType", L"Physical", 0u, L"Logical", 1u },
            { L"Microsoft.UI.Xaml.Media.Imaging.SvgImageSourceLoadStatus", L"Success", 0u, L"Other", 3u },
            { L"Microsoft.UI.Xaml.Media.LoadedImageSourceLoadStatus", L"Success", 0u, L"Other", 3u },
            { L"Microsoft.UI.Xaml.Media.StyleSimulations", L"None", 0u, L"BoldItalicSimulation", 3u },
            { L"Microsoft.UI.Xaml.Media.SweepDirection", L"Counterclockwise", 0u, L"Clockwise", 1u },
            { L"Windows.Media.Playback.FailedMediaStreamKind", L"Unknown", 0u, L"Video", 2u },
        };

        // Microsoft.UI.Xaml.Controls(.Primitives) enum types.
        const EnumCase c_controlsEnums[] =
        {
            { L"Microsoft.UI.Xaml.Controls.AutoSuggestionBoxTextChangeReason", L"UserInput", 0u, L"SuggestionChosen", 2u },
            { L"Microsoft.UI.Xaml.Controls.CommandBarDynamicOverflowAction", L"AddingToOverflow", 0u, L"RemovingFromOverflow", 1u },
            { L"Microsoft.UI.Xaml.Controls.ContentDialogPlacement", L"Popup", 0u, L"UnconstrainedPopup", 2u },
            { L"Microsoft.UI.Xaml.Controls.ContentDialogResult", L"None", 0u, L"Secondary", 2u },
            { L"Microsoft.UI.Xaml.Controls.Primitives.AnimationDirection", L"Left", 0u, L"Bottom", 3u },
            { L"Microsoft.UI.Xaml.Controls.Primitives.ComponentResourceLocation", L"Application", 0u, L"Nested", 1u },
            { L"Microsoft.UI.Xaml.Controls.Primitives.EdgeTransitionLocation", L"Left", 0u, L"Bottom", 3u },
            { L"Microsoft.UI.Xaml.Controls.Primitives.FlyoutPlacementMode", L"Top", 0u, L"Auto", 13u },
            { L"Microsoft.UI.Xaml.Controls.Primitives.FlyoutShowMode", L"Auto", 0u, L"TransientWithDismissOnPointerMoveAway", 3u },
            { L"Microsoft.UI.Xaml.Controls.Primitives.GeneratorDirection", L"Forward", 0u, L"Backward", 1u },
            { L"Microsoft.UI.Xaml.Controls.Primitives.ScrollEventType", L"SmallDecrement", 0u, L"EndScroll", 8u },
            { L"Microsoft.UI.Xaml.Controls.ScrollIntoViewAlignment", L"Default", 0u, L"Leading", 1u },
            { L"Microsoft.UI.Xaml.Controls.SelectionMode", L"Single", 0u, L"Extended", 2u },
            { L"Microsoft.UI.Xaml.Controls.SplitViewDisplayMode", L"Overlay", 0u, L"CompactInline", 3u },
            { L"Microsoft.UI.Xaml.Controls.SplitViewPanePlacement", L"Left", 0u, L"Right", 1u },
        };

        // Microsoft.UI.Xaml.Automation and Microsoft.UI.Xaml.Automation.Peers enum types.
        const EnumCase c_automationEnums[] =
        {
            { L"Microsoft.UI.Xaml.Automation.AnnotationType", L"Unknown", 60000u, L"CircularReferenceError", 60022u },
            { L"Microsoft.UI.Xaml.Automation.AutomationActiveEnd", L"None", 0u, L"End", 2u },
            { L"Microsoft.UI.Xaml.Automation.AutomationAnimationStyle", L"None", 0u, L"Other", 7u },
            { L"Microsoft.UI.Xaml.Automation.AutomationBulletStyle", L"None", 0u, L"Other", 6u },
            { L"Microsoft.UI.Xaml.Automation.AutomationCaretBidiMode", L"LTR", 0u, L"RTL", 1u },
            { L"Microsoft.UI.Xaml.Automation.AutomationCaretPosition", L"Unknown", 0u, L"BeginningOfLine", 2u },
            { L"Microsoft.UI.Xaml.Automation.AutomationFlowDirections", L"Default", 0u, L"Vertical", 3u },
            { L"Microsoft.UI.Xaml.Automation.AutomationOutlineStyles", L"None", 0u, L"Embossed", 4u },
            { L"Microsoft.UI.Xaml.Automation.AutomationStyleId", L"Heading1", 70001u, L"BulletedList", 70015u },
            { L"Microsoft.UI.Xaml.Automation.AutomationTextDecorationLineStyle", L"None", 0u, L"Other", 18u },
            { L"Microsoft.UI.Xaml.Automation.AutomationTextEditChangeType", L"None", 0u, L"CompositionFinalized", 3u },
            { L"Microsoft.UI.Xaml.Automation.DockPosition", L"Top", 0u, L"None", 5u },
            { L"Microsoft.UI.Xaml.Automation.ExpandCollapseState", L"Collapsed", 0u, L"LeafNode", 3u },
            { L"Microsoft.UI.Xaml.Automation.Peers.AutomationEvents", L"ToolTipOpened", 0u, L"Notification", 30u },
            { L"Microsoft.UI.Xaml.Automation.Peers.AutomationNavigationDirection", L"Parent", 0u, L"LastChild", 4u },
            { L"Microsoft.UI.Xaml.Automation.Peers.AutomationNotificationKind", L"ItemAdded", 0u, L"Other", 4u },
            { L"Microsoft.UI.Xaml.Automation.Peers.AutomationNotificationProcessing", L"ImportantAll", 0u, L"CurrentThenMostRecent", 4u },
            { L"Microsoft.UI.Xaml.Automation.Peers.AutomationOrientation", L"None", 0u, L"Vertical", 2u },
            { L"Microsoft.UI.Xaml.Automation.Peers.AutomationStructureChangeType", L"ChildAdded", 0u, L"ChildrenReordered", 5u },
            { L"Microsoft.UI.Xaml.Automation.Peers.PatternInterface", L"Invoke", 0u, L"CustomNavigation", 33u },
            { L"Microsoft.UI.Xaml.Automation.RowOrColumnMajor", L"RowMajor", 0u, L"Indeterminate", 2u },
            { L"Microsoft.UI.Xaml.Automation.ScrollAmount", L"LargeDecrement", 0u, L"SmallIncrement", 4u },
            { L"Microsoft.UI.Xaml.Automation.SupportedTextSelection", L"None", 0u, L"Multiple", 2u },
            { L"Microsoft.UI.Xaml.Automation.SynchronizedInputType", L"KeyUp", 1u, L"RightMouseDown", 32u },
            { L"Microsoft.UI.Xaml.Automation.ToggleState", L"Off", 0u, L"Indeterminate", 2u },
            { L"Microsoft.UI.Xaml.Automation.WindowInteractionState", L"Running", 0u, L"NotResponding", 4u },
            { L"Microsoft.UI.Xaml.Automation.WindowVisualState", L"Normal", 0u, L"Minimized", 2u },
            { L"Microsoft.UI.Xaml.Automation.ZoomUnit", L"NoAmount", 0u, L"SmallIncrement", 4u },
            // Peers enums whose boxes are also exercised by AutomationProperties; kept here so the table is complete.
            { L"Microsoft.UI.Xaml.Automation.Peers.AccessibilityView", L"Raw", 0u, L"Content", 2u },
            { L"Microsoft.UI.Xaml.Automation.Peers.AutomationControlType", L"Button", 0u, L"FlipView", 41u },
            { L"Microsoft.UI.Xaml.Automation.Peers.AutomationHeadingLevel", L"None", 0u, L"Level9", 9u },
            { L"Microsoft.UI.Xaml.Automation.Peers.AutomationLandmarkType", L"None", 0u, L"Search", 5u },
            { L"Microsoft.UI.Xaml.Automation.Peers.AutomationLiveSetting", L"Off", 0u, L"Assertive", 2u },
        };

        // Core, input and platform enum types.
        const EnumCase c_coreInputAndPlatformEnums[] =
        {
            { L"Microsoft.UI.Input.HoldingState", L"Started", 0u, L"Canceled", 2u },
            { L"Microsoft.UI.Input.PointerDeviceType", L"Touch", 0u, L"Mouse", 2u },
            { L"Microsoft.UI.Xaml.ApplicationHighContrastAdjustment", L"None", 0u, L"Auto", 4294967295u },
            { L"Microsoft.UI.Xaml.ApplicationRequiresPointerMode", L"Auto", 0u, L"WhenRequested", 1u },
            { L"Microsoft.UI.Xaml.ApplicationTheme", L"Light", 0u, L"Dark", 1u },
            { L"Microsoft.UI.Xaml.Data.BindingMode", L"OneWay", 1u, L"TwoWay", 3u },
            { L"Microsoft.UI.Xaml.Data.RelativeSourceMode", L"None", 0u, L"Self", 2u },
            { L"Microsoft.UI.Xaml.Data.UpdateSourceTrigger", L"Default", 0u, L"LostFocus", 3u },
            { L"Microsoft.UI.Xaml.Documents.LogicalDirection", L"Backward", 0u, L"Forward", 1u },
            { L"Microsoft.UI.Xaml.ElementSoundKind", L"Focus", 0u, L"GoBack", 6u },
            { L"Microsoft.UI.Xaml.ElementSoundPlayerState", L"Auto", 0u, L"On", 2u },
            { L"Microsoft.UI.Xaml.ElementSpatialAudioMode", L"Auto", 0u, L"On", 2u },
            { L"Microsoft.UI.Xaml.FocusVisualKind", L"DottedLine", 0u, L"Reveal", 2u },
            { L"Microsoft.UI.Xaml.GridUnitType", L"Auto", 0u, L"Star", 2u },
            { L"Microsoft.UI.Xaml.Input.FocusInputDeviceKind", L"None", 0u, L"GameController", 5u },
            { L"Microsoft.UI.Xaml.Input.FocusNavigationDirection", L"Next", 0u, L"None", 6u },
            { L"Microsoft.UI.Xaml.Input.InputScopeNameValue", L"Default", 0u, L"ChatWithoutEmoji", 68u },
            { L"Microsoft.UI.Xaml.Input.StandardUICommandKind", L"None", 0u, L"Redo", 16u },
            { L"Microsoft.UI.Xaml.Input.XYFocusNavigationStrategyOverride", L"None", 0u, L"RectilinearDistance", 4u },
            { L"Microsoft.UI.Xaml.Interop.NotifyCollectionChangedAction", L"Add", 0u, L"Reset", 4u },
            { L"Microsoft.UI.Xaml.Navigation.NavigationMode", L"New", 0u, L"Refresh", 3u },
            { L"Microsoft.UI.Xaml.Printing.PreviewPageCountType", L"Final", 0u, L"Intermediate", 1u },
            { L"Microsoft.UI.Xaml.Vector3TransitionComponents", L"X", 1u, L"Z", 4u },
            { L"Windows.ApplicationModel.DataTransfer.DataPackageOperation", L"DataPackageOperation_None", 0u, L"DataPackageOperation_BackgroundTarget", 536870912u },
            { L"Windows.Foundation.Collections.CollectionChange", L"Reset", 0u, L"ItemChanged", 3u },
            { L"Windows.System.VirtualKey", L"None", 0u, L"RightMenu", 165u },
            { L"Windows.System.VirtualKeyModifiers", L"None", 0u, L"Windows", 8u },
            { L"Windows.UI.Core.CoreCursorType", L"Arrow", 0u, L"Person", 15u },
            { L"Windows.UI.Xaml.Interop.TypeKind", L"Primitive", 0u, L"Custom", 2u },
        };

        // Enum types of private or feature-gated APIs.
        const EnumCase c_privateFeatureEnums[] =
        {
            { L"Microsoft.UI.Xaml.Controls.InputValidationErrorEventAction", L"Added", 0u, L"Removed", 1u },
            { L"Microsoft.UI.Xaml.Controls.InputValidationKind", L"Auto", 0u, L"Inline", 2u },
            { L"Microsoft.UI.Xaml.Controls.InputValidationMode", L"Auto", 0u, L"Disabled", 2u },
            { L"Microsoft.UI.Xaml.Controls.PanelScrollingDirection", L"None", 0u, L"Backward", 2u },
        };

        wxaml_interop::TypeName MetadataTypeName(const wchar_t* fullName)
        {
            wxaml_interop::TypeName type;
            type.Name = ref new Platform::String(fullName);
            type.Kind = wxaml_interop::TypeKind::Metadata;
            return type;
        }

        Platform::String^ GetRuntimeClassNameOf(Platform::Object^ value)
        {
            Microsoft::WRL::Wrappers::HString name;
            VERIFY_SUCCEEDED(reinterpret_cast<IInspectable*>(value)->GetRuntimeClassName(name.GetAddressOf()));
            return ref new Platform::String(name.GetRawBuffer(nullptr));
        }

        // Reads the value of an enum box. Enum boxes are numeric scalars, so their value is available as UInt32.
        UINT32 GetEnumBoxValue(Platform::Object^ value)
        {
            auto propertyValue = dynamic_cast<wf::IPropertyValue^>(value);
            VERIFY_IS_NOT_NULL(propertyValue);
            VERIFY_IS_TRUE(propertyValue->IsNumericScalar);
            return propertyValue->GetUInt32();
        }

        Platform::Object^ ConvertToEnum(const wchar_t* typeName, const wchar_t* text)
        {
            return xaml_markup::XamlBindingHelper::ConvertValue(MetadataTypeName(typeName), ref new Platform::String(text));
        }

        // COM identity through IUnknown; never throws.
        bool IsSameInstance(Platform::Object^ a, Platform::Object^ b)
        {
            if (a == nullptr || b == nullptr)
            {
                return a == nullptr && b == nullptr;
            }
            Microsoft::WRL::ComPtr<IUnknown> unknownA;
            Microsoft::WRL::ComPtr<IUnknown> unknownB;
            return SUCCEEDED(reinterpret_cast<IUnknown*>(a)->QueryInterface(IID_PPV_ARGS(&unknownA)))
                && SUCCEEDED(reinterpret_cast<IUnknown*>(b)->QueryInterface(IID_PPV_ARGS(&unknownB)))
                && unknownA.Get() == unknownB.Get();
        }

        // Returns the table entry for the given enum type name; fails the test if the table does not contain it.
        template <size_t N>
        EnumCase FindEnumCase(const EnumCase (&cases)[N], const wchar_t* typeName)
        {
            for (const auto& enumCase : cases)
            {
                if (wcscmp(enumCase.typeName, typeName) == 0)
                {
                    return enumCase;
                }
            }
            LOG_OUTPUT(L"Enum type %s is not in the table.", typeName);
            VERIFY_FAIL(L"Enum type missing from its table.");
            return cases[0];
        }

        void VerifyBoxIsEnumValue(Platform::Object^ box, const EnumCase& enumCase, UINT32 expectedValue)
        {
            VERIFY_IS_NOT_NULL(box);

            Platform::String^ expectedName = L"Windows.Foundation.IReference`1<" + ref new Platform::String(enumCase.typeName) + L">";
            Platform::String^ actualName = GetRuntimeClassNameOf(box);
            LOG_OUTPUT(L"  runtime class name: %s", actualName->Data());
            VERIFY_ARE_EQUAL(0, wcscmp(expectedName->Data(), actualName->Data()));
            VERIFY_ARE_EQUAL(expectedValue, GetEnumBoxValue(box));
        }

        // Converts the first and last members of the enum type from their names, then stores each box
        // on FrameworkElement.Tag (an Object-typed core property) and reads it back.
        void VerifyEnumRoundTrip(const EnumCase& enumCase, xaml::FrameworkElement^ holder)
        {
            LOG_OUTPUT(L"Enum type %s: '%s'=%u, '%s'=%u",
                enumCase.typeName, enumCase.firstMember, enumCase.firstValue, enumCase.lastMember, enumCase.lastValue);

            auto firstBox = ConvertToEnum(enumCase.typeName, enumCase.firstMember);
            VerifyBoxIsEnumValue(firstBox, enumCase, enumCase.firstValue);

            auto lastBox = ConvertToEnum(enumCase.typeName, enumCase.lastMember);
            VerifyBoxIsEnumValue(lastBox, enumCase, enumCase.lastValue);

            holder->Tag = firstBox;
            VerifyBoxIsEnumValue(holder->Tag, enumCase, enumCase.firstValue);

            holder->Tag = lastBox;
            VerifyBoxIsEnumValue(holder->Tag, enumCase, enumCase.lastValue);

            holder->ClearValue(xaml::FrameworkElement::TagProperty);
            VERIFY_IS_NULL(holder->Tag);
        }

        // Runs VerifyEnumRoundTrip for every case. An exception for one type is logged and counted so a single
        // run reports every type that cannot be converted; any such type fails the test.
        template <size_t N>
        void VerifyEnumTable(const EnumCase (&cases)[N])
        {
            RunOnUIThread([&cases]()
            {
                auto holder = ref new xaml_controls::Border();
                UINT failedTypes = 0;

                for (const auto& enumCase : cases)
                {
                    try
                    {
                        VerifyEnumRoundTrip(enumCase, holder);
                    }
                    catch (Platform::Exception^ e)
                    {
                        ++failedTypes;
                        LOG_OUTPUT(L"  FAILED: %s threw HRESULT 0x%08x", enumCase.typeName, static_cast<unsigned int>(e->HResult));
                    }
                }

                LOG_OUTPUT(L"%u of %u enum types threw.", failedTypes, static_cast<UINT>(N));
                VERIFY_ARE_EQUAL(0u, failedTypes);
            });
        }

        // Stores the first member, a second box converted from the same member name, the last member and the first
        // member again on 'property' of a fresh holder. The changed callback must run for the three value changes only.
        void VerifyEnumValueEquality(const EnumCase& enumCase, xaml::DependencyProperty^ property, const std::shared_ptr<int>& changes)
        {
            LOG_OUTPUT(L"Enum type %s: %u, %u, %u, %u", enumCase.typeName,
                enumCase.firstValue, enumCase.firstValue, enumCase.lastValue, enumCase.firstValue);

            auto first = ConvertToEnum(enumCase.typeName, enumCase.firstMember);
            auto equalToFirst = ConvertToEnum(enumCase.typeName, enumCase.firstMember);
            auto last = ConvertToEnum(enumCase.typeName, enumCase.lastMember);
            VerifyBoxIsEnumValue(equalToFirst, enumCase, enumCase.firstValue);
            LOG_OUTPUT(L"  the two first-member boxes are %s", IsSameInstance(first, equalToFirst) ? L"the same instance" : L"distinct instances");

            auto holder = ref new xaml_controls::Border();
            *changes = 0;

            holder->SetValue(property, first);
            VERIFY_ARE_EQUAL(1, *changes);

            holder->SetValue(property, equalToFirst);
            VERIFY_ARE_EQUAL(1, *changes);
            VerifyBoxIsEnumValue(holder->GetValue(property), enumCase, enumCase.firstValue);

            holder->SetValue(property, last);
            VERIFY_ARE_EQUAL(2, *changes);
            VerifyBoxIsEnumValue(holder->GetValue(property), enumCase, enumCase.lastValue);

            holder->SetValue(property, first);
            VERIFY_ARE_EQUAL(3, *changes);
            VerifyBoxIsEnumValue(holder->GetValue(property), enumCase, enumCase.firstValue);
        }

        // Runs VerifyEnumValueEquality for every case; a type whose conversion or store throws is logged and counted.
        template <size_t N>
        void VerifyEnumEqualityTable(const EnumCase (&cases)[N], xaml::DependencyProperty^ property, const std::shared_ptr<int>& changes,
            UINT& checkedTypes, UINT& failedTypes)
        {
            for (const auto& enumCase : cases)
            {
                ++checkedTypes;
                try
                {
                    VerifyEnumValueEquality(enumCase, property, changes);
                }
                catch (Platform::Exception^ e)
                {
                    ++failedTypes;
                    LOG_OUTPUT(L"  FAILED: %s threw HRESULT 0x%08x", enumCase.typeName, static_cast<unsigned int>(e->HResult));
                }
            }
        }
    }

    bool EnumBoxingIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool EnumBoxingIntegrationTests::TestSetup()
    {
        test_infra::TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool EnumBoxingIntegrationTests::TestCleanup()
    {
        test_infra::TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void EnumBoxingIntegrationTests::BoxesAutomationEnumsRoundTripThroughObjectProperty()
    {
        TestCleanupWrapper cleanup;
        VerifyEnumTable(c_automationEnums);
    }

    void EnumBoxingIntegrationTests::BoxesControlsEnumsRoundTripThroughObjectProperty()
    {
        TestCleanupWrapper cleanup;
        VerifyEnumTable(c_controlsEnums);
    }

    void EnumBoxingIntegrationTests::BoxesMediaAndAnimationEnumsRoundTripThroughObjectProperty()
    {
        TestCleanupWrapper cleanup;
        VerifyEnumTable(c_mediaAndAnimationEnums);
    }

    void EnumBoxingIntegrationTests::BoxesCoreInputAndPlatformEnumsRoundTripThroughObjectProperty()
    {
        TestCleanupWrapper cleanup;
        VerifyEnumTable(c_coreInputAndPlatformEnums);
    }

    void EnumBoxingIntegrationTests::BoxesPrivateFeatureEnumsRoundTripThroughObjectProperty()
    {
        TestCleanupWrapper cleanup;
        VerifyEnumTable(c_privateFeatureEnums);
    }

    void EnumBoxingIntegrationTests::EnumConversionRejectsUnknownMemberAndKeepsTag()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;

        RunOnUIThread([]()
        {
            const EnumCase alignment = FindEnumCase(c_mediaAndAnimationEnums, L"Microsoft.UI.Xaml.Media.AlignmentX");
            auto holder = ref new xaml_controls::Border();

            try
            {
                holder->Tag = ConvertToEnum(alignment.typeName, alignment.lastMember);
                VerifyBoxIsEnumValue(holder->Tag, alignment, alignment.lastValue);

                LOG_OUTPUT(L"An unknown member name is rejected.");
                VERIFY_THROWS_WINRT(
                    ConvertToEnum(alignment.typeName, L"NotAMemberOfAlignmentX"),
                    Platform::InvalidArgumentException^);

                LOG_OUTPUT(L"A member name of a different enum type is rejected.");
                VERIFY_THROWS_WINRT(
                    ConvertToEnum(alignment.typeName, L"Bottom"),
                    Platform::InvalidArgumentException^);

                LOG_OUTPUT(L"The previously stored box keeps its value.");
                VerifyBoxIsEnumValue(holder->Tag, alignment, alignment.lastValue);
            }
            catch (Platform::Exception^ e)
            {
                LOG_OUTPUT(L"Unexpected exception HRESULT 0x%08x", static_cast<unsigned int>(e->HResult));
                VERIFY_FAIL(L"Unexpected WinRT exception.");
            }
        });
    }

    void EnumBoxingIntegrationTests::EnumNumericMemberStringsMapToNamedMembers()
    {
        TestCleanupWrapper cleanup;

        RunOnUIThread([]()
        {
            const EnumCase cases[] =
            {
                FindEnumCase(c_mediaAndAnimationEnums, L"Microsoft.UI.Xaml.Media.AlignmentX"),
                FindEnumCase(c_automationEnums, L"Microsoft.UI.Xaml.Automation.AnnotationType"),        // values start at 60000
                FindEnumCase(c_automationEnums, L"Microsoft.UI.Xaml.Automation.SynchronizedInputType"), // flags-style values
                FindEnumCase(c_controlsEnums, L"Microsoft.UI.Xaml.Controls.Primitives.ScrollEventType"),
                FindEnumCase(c_coreInputAndPlatformEnums, L"Microsoft.UI.Xaml.ApplicationTheme")
            };

            auto holder = ref new xaml_controls::Border();

            for (const auto& enumCase : cases)
            {
                try
                {
                    LOG_OUTPUT(L"Enum type %s", enumCase.typeName);
                    wchar_t buffer[16] = {};
                    swprintf_s(buffer, L"%u", enumCase.lastValue);

                    auto byName = ConvertToEnum(enumCase.typeName, enumCase.lastMember);
                    auto byNumber = ConvertToEnum(enumCase.typeName, buffer);
                    VerifyBoxIsEnumValue(byNumber, enumCase, enumCase.lastValue);
                    VERIFY_ARE_EQUAL(GetEnumBoxValue(byName), GetEnumBoxValue(byNumber));

                    swprintf_s(buffer, L"%u", enumCase.firstValue);
                    VerifyBoxIsEnumValue(ConvertToEnum(enumCase.typeName, buffer), enumCase, enumCase.firstValue);

                    LOG_OUTPUT(L"Storing an equal value again keeps it.");
                    holder->Tag = byName;
                    holder->Tag = byNumber;
                    VerifyBoxIsEnumValue(holder->Tag, enumCase, enumCase.lastValue);
                }
                catch (Platform::Exception^ e)
                {
                    LOG_OUTPUT(L"Unexpected exception HRESULT 0x%08x for %s", static_cast<unsigned int>(e->HResult), enumCase.typeName);
                    VERIFY_FAIL(L"Unexpected WinRT exception.");
                }
            }
        });
    }

    void EnumBoxingIntegrationTests::EnumBoxesSetOnEnumTypedPropertiesReadBackAsTypedValues()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors;

        RunOnUIThread([]()
        {
            // Sets the box converted from 'member' on 'property' and checks the typed read and the boxed GetValue read.
            // Setting an enum box on a property of that enum type converts it to the enum value and back.
            auto setAndVerify = [](xaml::DependencyObject^ owner, xaml::DependencyProperty^ property, const wchar_t* typeName,
                const wchar_t* member, UINT32 expected, std::function<UINT32()> readTyped)
            {
                LOG_OUTPUT(L"  %s.%s (expected %u)", typeName, member, expected);
                try
                {
                    owner->SetValue(property, ConvertToEnum(typeName, member));
                }
                catch (Platform::Exception^ e)
                {
                    LOG_OUTPUT(L"  SetValue threw HRESULT 0x%08x", static_cast<unsigned int>(e->HResult));
                    VERIFY_FAIL(L"Setting an enum box on a property of that enum type must succeed.");
                    return;
                }
                VERIFY_ARE_EQUAL(expected, readTyped());
                auto boxed = owner->GetValue(property);
                Platform::String^ expectedName = L"Windows.Foundation.IReference`1<" + ref new Platform::String(typeName) + L">";
                VERIFY_ARE_EQUAL(0, wcscmp(expectedName->Data(), GetRuntimeClassNameOf(boxed)->Data()));
                VERIFY_ARE_EQUAL(expected, GetEnumBoxValue(boxed));
            };

            LOG_OUTPUT(L"AutomationAnnotation.Type (AnnotationType).");
            auto annotation = ref new xaml_automation::AutomationAnnotation();
            auto readAnnotationType = [annotation]() { return static_cast<UINT32>(annotation->Type); };
            setAndVerify(annotation, xaml_automation::AutomationAnnotation::TypeProperty, L"Microsoft.UI.Xaml.Automation.AnnotationType",
                L"SpellingError", static_cast<UINT32>(xaml_automation::AnnotationType::SpellingError), readAnnotationType);
            setAndVerify(annotation, xaml_automation::AutomationAnnotation::TypeProperty, L"Microsoft.UI.Xaml.Automation.AnnotationType",
                L"Comment", static_cast<UINT32>(xaml_automation::AnnotationType::Comment), readAnnotationType);

            LOG_OUTPUT(L"ListBox.SelectionMode (SelectionMode).");
            auto listBox = ref new xaml_controls::ListBox();
            auto readSelectionMode = [listBox]() { return static_cast<UINT32>(listBox->SelectionMode); };
            setAndVerify(listBox, xaml_controls::ListBox::SelectionModeProperty, L"Microsoft.UI.Xaml.Controls.SelectionMode",
                L"Multiple", static_cast<UINT32>(xaml_controls::SelectionMode::Multiple), readSelectionMode);
            setAndVerify(listBox, xaml_controls::ListBox::SelectionModeProperty, L"Microsoft.UI.Xaml.Controls.SelectionMode",
                L"Extended", static_cast<UINT32>(xaml_controls::SelectionMode::Extended), readSelectionMode);

            LOG_OUTPUT(L"EasingFunctionBase.EasingMode (EasingMode).");
            auto ease = ref new xaml_animation::BackEase();
            auto readEasingMode = [ease]() { return static_cast<UINT32>(ease->EasingMode); };
            setAndVerify(ease, xaml_animation::EasingFunctionBase::EasingModeProperty, L"Microsoft.UI.Xaml.Media.Animation.EasingMode",
                L"EaseIn", static_cast<UINT32>(xaml_animation::EasingMode::EaseIn), readEasingMode);
            setAndVerify(ease, xaml_animation::EasingFunctionBase::EasingModeProperty, L"Microsoft.UI.Xaml.Media.Animation.EasingMode",
                L"EaseInOut", static_cast<UINT32>(xaml_animation::EasingMode::EaseInOut), readEasingMode);

            LOG_OUTPUT(L"Timeline.FillBehavior (FillBehavior).");
            auto storyboard = ref new xaml_animation::Storyboard();
            auto readFillBehavior = [storyboard]() { return static_cast<UINT32>(storyboard->FillBehavior); };
            setAndVerify(storyboard, xaml_animation::Timeline::FillBehaviorProperty, L"Microsoft.UI.Xaml.Media.Animation.FillBehavior",
                L"Stop", static_cast<UINT32>(xaml_animation::FillBehavior::Stop), readFillBehavior);
            setAndVerify(storyboard, xaml_animation::Timeline::FillBehaviorProperty, L"Microsoft.UI.Xaml.Media.Animation.FillBehavior",
                L"HoldEnd", static_cast<UINT32>(xaml_animation::FillBehavior::HoldEnd), readFillBehavior);

            LOG_OUTPUT(L"TileBrush.AlignmentX (AlignmentX).");
            auto brush = ref new xaml_media::ImageBrush();
            auto readAlignmentX = [brush]() { return static_cast<UINT32>(brush->AlignmentX); };
            setAndVerify(brush, xaml_media::TileBrush::AlignmentXProperty, L"Microsoft.UI.Xaml.Media.AlignmentX",
                L"Right", static_cast<UINT32>(xaml_media::AlignmentX::Right), readAlignmentX);
            setAndVerify(brush, xaml_media::TileBrush::AlignmentXProperty, L"Microsoft.UI.Xaml.Media.AlignmentX",
                L"Left", static_cast<UINT32>(xaml_media::AlignmentX::Left), readAlignmentX);

            LOG_OUTPUT(L"Attached properties registered with the BindingMode and GridUnitType enum types.");
            auto bindingModeProperty = xaml::DependencyProperty::RegisterAttached(
                L"EnumBoxingIntegrationTests_BindingMode", xaml_data::BindingMode::typeid, xaml_controls::Border::typeid, nullptr);
            auto gridUnitTypeProperty = xaml::DependencyProperty::RegisterAttached(
                L"EnumBoxingIntegrationTests_GridUnitType", xaml::GridUnitType::typeid, xaml_controls::Border::typeid, nullptr);
            auto holder = ref new xaml_controls::Border();
            auto readBindingMode = [holder, bindingModeProperty]() { return static_cast<UINT32>(safe_cast<xaml_data::BindingMode>(holder->GetValue(bindingModeProperty))); };
            setAndVerify(holder, bindingModeProperty, L"Microsoft.UI.Xaml.Data.BindingMode",
                L"TwoWay", static_cast<UINT32>(xaml_data::BindingMode::TwoWay), readBindingMode);
            setAndVerify(holder, bindingModeProperty, L"Microsoft.UI.Xaml.Data.BindingMode",
                L"OneTime", static_cast<UINT32>(xaml_data::BindingMode::OneTime), readBindingMode);
            auto readGridUnitType = [holder, gridUnitTypeProperty]() { return static_cast<UINT32>(safe_cast<xaml::GridUnitType>(holder->GetValue(gridUnitTypeProperty))); };
            setAndVerify(holder, gridUnitTypeProperty, L"Microsoft.UI.Xaml.GridUnitType",
                L"Star", static_cast<UINT32>(xaml::GridUnitType::Star), readGridUnitType);
            setAndVerify(holder, gridUnitTypeProperty, L"Microsoft.UI.Xaml.GridUnitType",
                L"Pixel", static_cast<UINT32>(xaml::GridUnitType::Pixel), readGridUnitType);
        });
    }

    void EnumBoxingIntegrationTests::EqualEnumBoxStoredOnObjectPropertyDoesNotRaiseChangedCallback()
    {
        TestCleanupWrapper cleanup;

        RunOnUIThread([]()
        {
            struct EqualStoreCase
            {
                const wchar_t* typeName;
                const wchar_t* member;
                UINT32 value;
                const wchar_t* otherMember;
            };
            const EqualStoreCase cases[] =
            {
                { L"Microsoft.UI.Xaml.Automation.AnnotationType", L"SpellingError", static_cast<UINT32>(xaml_automation::AnnotationType::SpellingError), L"Comment" },
                { L"Microsoft.UI.Xaml.Media.Animation.FillBehavior", L"Stop", static_cast<UINT32>(xaml_animation::FillBehavior::Stop), L"HoldEnd" },
                { L"Microsoft.UI.Xaml.GridUnitType", L"Star", static_cast<UINT32>(xaml::GridUnitType::Star), L"Pixel" },
                { L"Microsoft.UI.Xaml.Media.AlignmentX", L"Right", static_cast<UINT32>(xaml_media::AlignmentX::Right), L"Left" },
                { L"Microsoft.UI.Xaml.Controls.SelectionMode", L"Multiple", static_cast<UINT32>(xaml_controls::SelectionMode::Multiple), L"Single" },
                { L"Microsoft.UI.Xaml.Media.Animation.EasingMode", L"EaseIn", static_cast<UINT32>(xaml_animation::EasingMode::EaseIn), L"EaseOut" },
                { L"Microsoft.UI.Xaml.Data.BindingMode", L"TwoWay", static_cast<UINT32>(xaml_data::BindingMode::TwoWay), L"OneTime" },
            };

            // A PropertyMetadata changed callback of a custom property is only invoked when the old and new values differ;
            // two boxes of the same enum member compare equal by value.
            int caseIndex = 0;
            for (const auto& testCase : cases)
            {
                LOG_OUTPUT(L"Enum type %s", testCase.typeName);
                auto changes = std::make_shared<int>(0);
                auto metadata = ref new xaml::PropertyMetadata(nullptr, ref new xaml::PropertyChangedCallback(
                    [changes](xaml::DependencyObject^, xaml::DependencyPropertyChangedEventArgs^)
                    {
                        ++(*changes);
                    }));
                auto property = xaml::DependencyProperty::RegisterAttached(
                    ref new Platform::String(L"EnumBoxingIntegrationTests_EqualStore") + (++caseIndex).ToString(), Platform::Object::typeid, xaml_controls::Border::typeid, metadata);
                auto holder = ref new xaml_controls::Border();

                wchar_t number[16] = {};
                swprintf_s(number, L"%u", testCase.value);
                auto byName = ConvertToEnum(testCase.typeName, testCase.member);
                auto byNumber = ConvertToEnum(testCase.typeName, number);
                auto other = ConvertToEnum(testCase.typeName, testCase.otherMember);
                VERIFY_ARE_EQUAL(testCase.value, GetEnumBoxValue(byName));
                VERIFY_ARE_EQUAL(testCase.value, GetEnumBoxValue(byNumber));
                VERIFY_ARE_NOT_EQUAL(testCase.value, GetEnumBoxValue(other));
                LOG_OUTPUT(L"  the two equal boxes are %s", IsSameInstance(byName, byNumber) ? L"the same instance" : L"distinct instances");

                try
                {
                    holder->SetValue(property, byName);
                    VERIFY_ARE_EQUAL(1, *changes);
                    VERIFY_ARE_EQUAL(testCase.value, GetEnumBoxValue(holder->GetValue(property)));

                    LOG_OUTPUT(L"  storing an equal value does not raise the callback.");
                    holder->SetValue(property, byNumber);
                    VERIFY_ARE_EQUAL(1, *changes);
                    VERIFY_ARE_EQUAL(testCase.value, GetEnumBoxValue(holder->GetValue(property)));

                    LOG_OUTPUT(L"  storing a different member raises it once.");
                    holder->SetValue(property, other);
                    VERIFY_ARE_EQUAL(2, *changes);
                    VERIFY_ARE_EQUAL(GetEnumBoxValue(other), GetEnumBoxValue(holder->GetValue(property)));
                }
                catch (Platform::Exception^ e)
                {
                    LOG_OUTPUT(L"  SetValue threw HRESULT 0x%08x", static_cast<unsigned int>(e->HResult));
                    VERIFY_FAIL(L"Storing enum boxes on an Object-typed property must succeed.");
                }
            }
        });
    }

    void EnumBoxingIntegrationTests::EnumBoxesOfEveryTableTypeCompareByValueOnObjectProperty()
    {
        TestCleanupWrapper cleanup;

        RunOnUIThread([]()
        {
            auto changes = std::make_shared<int>(0);
            auto metadata = ref new xaml::PropertyMetadata(nullptr, ref new xaml::PropertyChangedCallback(
                [changes](xaml::DependencyObject^, xaml::DependencyPropertyChangedEventArgs^)
                {
                    ++(*changes);
                }));
            auto property = xaml::DependencyProperty::RegisterAttached(
                L"EnumBoxingIntegrationTests_ValueEquality", Platform::Object::typeid, xaml_controls::Border::typeid, metadata);

            UINT checkedTypes = 0;
            UINT failedTypes = 0;
            VerifyEnumEqualityTable(c_automationEnums, property, changes, checkedTypes, failedTypes);
            VerifyEnumEqualityTable(c_controlsEnums, property, changes, checkedTypes, failedTypes);
            VerifyEnumEqualityTable(c_mediaAndAnimationEnums, property, changes, checkedTypes, failedTypes);
            VerifyEnumEqualityTable(c_coreInputAndPlatformEnums, property, changes, checkedTypes, failedTypes);
            // The input-validation enum types are left out: comparing two of their boxes fails with E_NOINTERFACE,
            // because the known-type IID table has no IReference IID for them (c_aTypeUUIDs in StaticMetadata.g.cpp).
            const EnumCase panelScrollingDirection[] =
            {
                FindEnumCase(c_privateFeatureEnums, L"Microsoft.UI.Xaml.Controls.PanelScrollingDirection")
            };
            VerifyEnumEqualityTable(panelScrollingDirection, property, changes, checkedTypes, failedTypes);

            LOG_OUTPUT(L"%u of %u enum types threw.", failedTypes, checkedTypes);
            VERIFY_ARE_EQUAL(0u, failedTypes);
        });
    }

} } } } } }