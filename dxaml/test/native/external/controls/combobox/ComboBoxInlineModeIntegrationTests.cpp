// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "ComboBoxInlineModeIntegrationTests.h"
#include "ComboBoxCoverageTestHelpers.h"

#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <TreeHelper.h>
#include <ControlHelper.h>
#include <cmath>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace ComboBox {

    namespace
    {
        using namespace CoverageHelpers;

        // Geometry of every item. All values are multiples of 4 DIPs so they stay exact at the usual scale factors,
        // and every margin/padding side differs so a layout computed from the wrong side gives a different value.
        const double c_itemHeight = 40.0;
        const double c_itemWidth = 120.0;
        const double c_itemMarginTop = 8.0;
        const double c_itemMarginBottom = 4.0;
        const double c_itemPaddingTop = 4.0;
        const double c_itemPaddingBottom = 12.0;

        // Height of one row of the StackPanel items panel (item height plus its vertical margins).
        const double c_rowHeight = c_itemHeight + c_itemMarginTop + c_itemMarginBottom;

        // A closed inline ComboBox shows one row without the padding that spaces the rows out when it is open.
        const double c_closedHostHeight = c_rowHeight - (c_itemPaddingTop + c_itemPaddingBottom);

        // Height the last item is grown to while an inline drop-down is open.
        const double c_grownItemHeight = 60.0;
        const double c_grownOpenHeight = c_rowHeight * 3 + c_grownItemHeight + c_itemMarginTop + c_itemMarginBottom;

        const double c_flyoutButtonWidth = 80.0;
        const double c_rootWidth = 400.0;

        const wchar_t* const c_itemNames[] = { L"One", L"Two", L"Three", L"Four", L"Five", L"Six", };

        // Offset that slides the items presenter up so that the row at the given index is the visible one: the top
        // of the row's slot plus the row's top padding.
        double OffsetForIndex(int index)
        {
            return -(c_rowHeight * index) - c_itemPaddingTop;
        }

        // The template parts that make a ComboBox use the small-form-factor (inline/full) modes.
        struct SmallFormFactorParts
        {
            xaml_controls::Grid^ hostParent = nullptr;
            xaml_controls::Canvas^ host = nullptr;
            xaml_controls::ItemsPresenter^ presenter = nullptr;
            xaml_media::TranslateTransform^ translateTransform = nullptr;
            xaml_controls::Button^ flyoutButton = nullptr;
        };

        // Helpers that take XAML objects must be called on the UI thread.

        // Creates an item with the same geometry as the items in the scene markup.
        xaml_controls::ComboBoxItem^ CreateSizedItem(int index)
        {
            auto item = ref new xaml_controls::ComboBoxItem();
            item->Content = ref new Platform::String(c_itemNames[index]);
            item->Height = c_itemHeight;
            item->MinHeight = 0.0;
            item->Width = c_itemWidth;
            item->MinWidth = 0.0;
            item->Margin = xaml::ThicknessHelper::FromLengths(0.0, c_itemMarginTop, 0.0, c_itemMarginBottom);
            item->Padding = xaml::ThicknessHelper::FromLengths(0.0, c_itemPaddingTop, 0.0, c_itemPaddingBottom);
            return item;
        }

        // Loads a Grid with a Button followed by a ComboBox that uses a template
        // with all the small-form-factor parts, makes it the window content and returns the ComboBox. The
        // ItemsPresenter is a direct child of the ItemsPresenterHost Canvas; with hostSibling, a 4x4 Rectangle
        // precedes it in the Canvas. The template has no storyboards, so closing finishes synchronously.
        xaml_controls::ComboBox^ LoadSmallFormFactorScene(int itemCount, int selectedIndex, bool hostSibling, xaml_controls::Button^* otherButton = nullptr)
        {
            std::wstring markup =
                L"<Grid xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml'"
                L"      Width='400' HorizontalAlignment='Left' VerticalAlignment='Top'>"
                L"<Grid.Resources>"
                L"<ControlTemplate x:Key='SmallFormFactorComboBoxTemplate' TargetType='ComboBox'>"
                L"<Grid x:Name='TemplateRoot'>"
                L"<VisualStateManager.VisualStateGroups>"
                L"<VisualStateGroup x:Name='CommonStates'>"
                L"<VisualState x:Name='Normal'/><VisualState x:Name='PointerOver'/><VisualState x:Name='Pressed'/>"
                L"<VisualState x:Name='Disabled'/><VisualState x:Name='Highlighted'/>"
                L"</VisualStateGroup>"
                L"<VisualStateGroup x:Name='PresenterStates'>"
                L"<VisualState x:Name='Full'/><VisualState x:Name='InlineNormal'/><VisualState x:Name='InlinePlaceholder'/>"
                L"</VisualStateGroup>"
                L"<VisualStateGroup x:Name='DropDownStates'>"
                L"<VisualState x:Name='Opened'/><VisualState x:Name='Closed'/>"
                L"</VisualStateGroup>"
                L"</VisualStateManager.VisualStateGroups>"
                L"<Grid.RowDefinitions><RowDefinition Height='Auto'/><RowDefinition Height='Auto'/></Grid.RowDefinitions>"
                L"<Grid x:Name='HostParent'>"
                L"<Canvas x:Name='ItemsPresenterHost' HorizontalAlignment='Left' VerticalAlignment='Top'>";
            if (hostSibling)
            {
                markup += L"<Rectangle x:Name='HostSibling' Width='4' Height='4'/>";
            }
            markup +=
                L"<ItemsPresenter x:Name='ItemsPresenter'>"
                L"<ItemsPresenter.RenderTransform><TranslateTransform x:Name='ItemsPresenterTranslateTransform'/></ItemsPresenter.RenderTransform>"
                L"</ItemsPresenter>"
                L"</Canvas>"
                L"</Grid>"
                L"<Button x:Name='FlyoutButton' Grid.Row='1' Content='Open' Width='80' MinWidth='0' Height='32' MinHeight='0' HorizontalAlignment='Left'/>"
                L"</Grid>"
                L"</ControlTemplate>"
                L"</Grid.Resources>"
                L"<StackPanel>"
                L"<Button x:Name='otherButton' Content='Other' Width='80' Height='32' HorizontalAlignment='Left'/>"
                L"<ComboBox x:Name='comboBox' Template='{StaticResource SmallFormFactorComboBoxTemplate}' HorizontalAlignment='Left'";
            if (selectedIndex >= 0)
            {
                markup += L" SelectedIndex='" + std::to_wstring(selectedIndex) + L"'";
            }
            markup += L"><ComboBox.ItemsPanel><ItemsPanelTemplate><StackPanel/></ItemsPanelTemplate></ComboBox.ItemsPanel>";
            for (int i = 0; i < itemCount; ++i)
            {
                markup += L"<ComboBoxItem Content='";
                markup += c_itemNames[i];
                markup += L"' Height='40' MinHeight='0' Width='120' MinWidth='0' Margin='0,8,0,4' Padding='0,4,0,12'";
                // The second item has its own ContentTemplate so SelectionBoxItemTemplate can be checked.
                markup += (i == 1)
                    ? L"><ComboBoxItem.ContentTemplate><DataTemplate><TextBlock Text='{Binding}'/></DataTemplate></ComboBoxItem.ContentTemplate></ComboBoxItem>"
                    : L"/>";
            }
            markup += L"</ComboBox></StackPanel></Grid>";

            auto root = safe_cast<xaml_controls::Grid^>(xaml_markup::XamlReader::Load(ref new Platform::String(markup.c_str())));
            if (otherButton)
            {
                *otherButton = safe_cast<xaml_controls::Button^>(root->FindName(L"otherButton"));
            }
            TestServices::WindowHelper->WindowContent = root;
            return safe_cast<xaml_controls::ComboBox^>(root->FindName(L"comboBox"));
        }

        SmallFormFactorParts GetSmallFormFactorParts(xaml_controls::ComboBox^ comboBox)
        {
            SmallFormFactorParts parts;
            parts.hostParent = dynamic_cast<xaml_controls::Grid^>(TreeHelper::GetVisualChildByName(comboBox, L"HostParent"));
            parts.host = dynamic_cast<xaml_controls::Canvas^>(TreeHelper::GetVisualChildByName(comboBox, L"ItemsPresenterHost"));
            parts.presenter = dynamic_cast<xaml_controls::ItemsPresenter^>(TreeHelper::GetVisualChildByName(comboBox, L"ItemsPresenter"));
            if (parts.presenter)
            {
                parts.translateTransform = dynamic_cast<xaml_media::TranslateTransform^>(parts.presenter->RenderTransform);
            }
            parts.flyoutButton = dynamic_cast<xaml_controls::Button^>(TreeHelper::GetVisualChildByName(comboBox, L"FlyoutButton"));

            VERIFY_IS_NOT_NULL(parts.hostParent);
            VERIFY_IS_NOT_NULL(parts.host);
            VERIFY_IS_NOT_NULL(parts.presenter);
            VERIFY_IS_NOT_NULL(parts.translateTransform);
            VERIFY_IS_NOT_NULL(parts.flyoutButton);
            return parts;
        }

        void VerifyDouble(double expected, double actual, const wchar_t* what)
        {
            LOG_OUTPUT(L"%s: actual %f, expected %f.", what, actual, expected);
            VERIFY_IS_TRUE(std::abs(expected - actual) < 0.01);
        }

        // Clicks the button through its automation peer's Invoke pattern.
        bool InvokeButton(xaml_controls::Button^ button)
        {
            auto peer = xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(button);
            auto invokeProvider = peer ? dynamic_cast<xaml_automation::Provider::IInvokeProvider^>(peer->GetPattern(xaml_automation_peers::PatternInterface::Invoke)) : nullptr;
            if (!invokeProvider)
            {
                LOG_OUTPUT(L"The button has no Invoke pattern.");
                return false;
            }
            return CallProduct(L"Invoke", [invokeProvider]() { invokeProvider->Invoke(); });
        }

        // A closed inline ComboBox: the host shows one row, and the items presenter is
        // slid up by expectedOffset.
        void VerifyClosedInlineLayout(xaml_controls::ComboBox^ comboBox, const SmallFormFactorParts& parts, double expectedOffset)
        {
            VerifyDouble(c_closedHostHeight, comboBox->TemplateSettings->DropDownClosedHeight, L"DropDownClosedHeight");
            VerifyDouble(expectedOffset, comboBox->TemplateSettings->DropDownOffset, L"DropDownOffset");
            VerifyDouble(expectedOffset, parts.translateTransform->Y, L"ItemsPresenterTranslateTransform.Y");
            VerifyDouble(c_closedHostHeight, parts.host->Height, L"ItemsPresenterHost.Height");
        }

        // An open inline ComboBox: the opened height is the height of all the rows and
        // the items presenter is not slid. (Opening only updates the template settings; the template's Opened state is
        // expected to use them.)
        void VerifyOpenInlineTemplateSettings(xaml_controls::ComboBox^ comboBox, const SmallFormFactorParts& parts, double expectedHeight)
        {
            VerifyDouble(expectedHeight, parts.presenter->ActualHeight, L"ItemsPresenter.ActualHeight");
            VerifyDouble(expectedHeight, comboBox->TemplateSettings->DropDownOpenedHeight, L"DropDownOpenedHeight");
            VerifyDouble(0.0, comboBox->TemplateSettings->DropDownOffset, L"DropDownOffset");
        }

        // An open inline ComboBox after it applied the layout to the parts.
        void VerifyOpenInlineLayout(xaml_controls::ComboBox^ comboBox, const SmallFormFactorParts& parts, double expectedHeight)
        {
            VerifyOpenInlineTemplateSettings(comboBox, parts, expectedHeight);
            VerifyDouble(0.0, parts.translateTransform->Y, L"ItemsPresenterTranslateTransform.Y");
            VerifyDouble(expectedHeight, parts.host->Height, L"ItemsPresenterHost.Height");
        }

        // The ComboBox clips the items host to the size of the host's parent.
        void VerifyHostClip(const SmallFormFactorParts& parts, double expectedWidth, double expectedHeight)
        {
            VerifyDouble(expectedWidth, parts.hostParent->ActualWidth, L"HostParent.ActualWidth");
            VerifyDouble(expectedHeight, parts.hostParent->ActualHeight, L"HostParent.ActualHeight");

            auto clip = dynamic_cast<xaml_media::RectangleGeometry^>(parts.host->Clip);
            VERIFY_IS_NOT_NULL(clip);
            if (clip)
            {
                VerifyDouble(0.0, clip->Rect.X, L"Clip.X");
                VerifyDouble(0.0, clip->Rect.Y, L"Clip.Y");
                VerifyDouble(expectedWidth, clip->Rect.Width, L"Clip.Width");
                VerifyDouble(expectedHeight, clip->Rect.Height, L"Clip.Height");
            }
        }

        // Returns the index of the ItemsPresenter in the host's children, or -1.
        int PresenterIndexInHost(const SmallFormFactorParts& parts)
        {
            unsigned int index = 0;
            return parts.host->Children->IndexOf(parts.presenter, &index) ? static_cast<int>(index) : -1;
        }

        bool IsFocused(xaml_controls::ComboBox^ comboBox, xaml::DependencyObject^ element)
        {
            return ControlHelper::AreSameObject(element, xaml_input::FocusManager::GetFocusedElement(comboBox->XamlRoot));
        }
    }

    bool ComboBoxInlineModeIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool ComboBoxInlineModeIntegrationTests::TestSetup()
    {
        test_infra::TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool ComboBoxInlineModeIntegrationTests::TestCleanup()
    {
        test_infra::TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    //
    // Test Cases
    //
    void ComboBoxInlineModeIntegrationTests::InlineTemplateOpensAndClosesInPlaceViaFlyoutButton()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::ComboBox^ comboBox = nullptr;
        xaml_controls::Button^ otherButton = nullptr;
        SmallFormFactorParts parts;
        DropDownTracker dd;

        RunOnUIThread([&]()
        {
            comboBox = LoadSmallFormFactorScene(4 /*itemCount*/, -1 /*selectedIndex*/, false /*hostSibling*/, &otherButton);
            dd.Attach(comboBox);
        });
        WaitForIdle();

        RunOnUIThread([&]()
        {
            parts = GetSmallFormFactorParts(comboBox);

            LOG_OUTPUT(L"Closed with nothing selected: one row is shown, positioned as if the first item were selected.");
            VERIFY_IS_FALSE(comboBox->IsDropDownOpen);
            VERIFY_ARE_EQUAL(-1, comboBox->SelectedIndex);
            VERIFY_IS_NULL(comboBox->SelectionBoxItem);
            VerifyClosedInlineLayout(comboBox, parts, OffsetForIndex(0));
            VerifyState(comboBox, L"PresenterStates", L"InlinePlaceholder");
            VerifyNotInState(comboBox, L"CommonStates", L"Highlighted");
            VERIFY_ARE_EQUAL(0, dd->openedCount);
            VERIFY_ARE_EQUAL(0, dd->closedCount);

            VERIFY_IS_TRUE(otherButton->Focus(xaml::FocusState::Keyboard));
        });
        WaitForIdle();

        LOG_OUTPUT(L"Open programmatically while another element has focus.");
        RunOnUIThread([&]() { VERIFY_IS_TRUE(IsFocused(comboBox, otherButton)); });
        dd.SetOpenAndWait(true);

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(1, dd->openedCount);
            VERIFY_ARE_EQUAL(0, dd->closedCount);
            VERIFY_IS_TRUE(comboBox->IsDropDownOpen);
            // The inline drop-down takes focus when it opens.
            VERIFY_IS_TRUE(IsFocused(comboBox, comboBox));
            VerifyOpenInlineTemplateSettings(comboBox, parts, c_rowHeight * 4);
            VerifyState(comboBox, L"CommonStates", L"Highlighted");
            VerifyState(comboBox, L"PresenterStates", L"InlineNormal");
            VerifyState(comboBox, L"DropDownStates", L"Opened");
            VERIFY_ARE_EQUAL(-1, comboBox->SelectedIndex);
        });

        LOG_OUTPUT(L"Close programmatically.");
        dd.SetOpenAndWait(false);

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(1, dd->openedCount);
            VERIFY_ARE_EQUAL(1, dd->closedCount);
            VERIFY_IS_FALSE(comboBox->IsDropDownOpen);
            VERIFY_IS_NULL(comboBox->SelectionBoxItem);
            VerifyClosedInlineLayout(comboBox, parts, OffsetForIndex(0));
            VerifyHostClip(parts, c_itemWidth, c_closedHostHeight);
            VerifyState(comboBox, L"PresenterStates", L"InlinePlaceholder");
            VerifyState(comboBox, L"DropDownStates", L"Closed");
            VerifyNotInState(comboBox, L"CommonStates", L"Highlighted");
            // Closing does not move focus.
            VERIFY_IS_TRUE(IsFocused(comboBox, comboBox));

            VERIFY_IS_TRUE(otherButton->Focus(xaml::FocusState::Keyboard));
        });
        WaitForIdle();

        LOG_OUTPUT(L"Open with a mouse click on the FlyoutButton part.");
        dd->opened.Reset();
        TestServices::InputHelper->LeftMouseClick(parts.flyoutButton);
        dd->opened.WaitForDefault();
        WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(2, dd->openedCount);
            VERIFY_ARE_EQUAL(1, dd->closedCount);
            VERIFY_IS_TRUE(comboBox->IsDropDownOpen);
            // The click already moved focus into the ComboBox (to the FlyoutButton), so opening leaves it there.
            VERIFY_IS_TRUE(IsFocused(comboBox, parts.flyoutButton));
            VerifyOpenInlineTemplateSettings(comboBox, parts, c_rowHeight * 4);
            VerifyState(comboBox, L"CommonStates", L"Highlighted");
            VerifyState(comboBox, L"PresenterStates", L"InlineNormal");
            VerifyState(comboBox, L"DropDownStates", L"Opened");

            LOG_OUTPUT(L"Grow the last item while open: the open host is resized to all the rows.");
            VERIFY_ARE_EQUAL(4u, comboBox->Items->Size);
            safe_cast<xaml_controls::ComboBoxItem^>(comboBox->Items->GetAt(3))->Height = c_grownItemHeight;
        });
        WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(comboBox->IsDropDownOpen);
            VerifyOpenInlineLayout(comboBox, parts, c_grownOpenHeight);
            VerifyHostClip(parts, c_itemWidth, c_grownOpenHeight);
            VerifyState(comboBox, L"DropDownStates", L"Opened");

            LOG_OUTPUT(L"Select the third item while open: the open list does not move.");
            comboBox->SelectedIndex = 2;
        });
        WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(comboBox->IsDropDownOpen);
            VERIFY_ARE_EQUAL(2, comboBox->SelectedIndex);
            VerifyOpenInlineLayout(comboBox, parts, c_grownOpenHeight);
        });

        LOG_OUTPUT(L"Close programmatically with the third item selected.");
        dd.SetOpenAndWait(false);

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(2, dd->openedCount);
            VERIFY_ARE_EQUAL(2, dd->closedCount);
            VERIFY_IS_FALSE(comboBox->IsDropDownOpen);
            VERIFY_ARE_EQUAL(2, comboBox->SelectedIndex);
            VerifyString(L"Three", comboBox->SelectionBoxItem, L"SelectionBoxItem");
            VerifyClosedInlineLayout(comboBox, parts, OffsetForIndex(2));
            VerifyHostClip(parts, c_itemWidth, c_closedHostHeight);
            VerifyState(comboBox, L"PresenterStates", L"InlineNormal");
            VerifyState(comboBox, L"DropDownStates", L"Closed");
            VerifyNotInState(comboBox, L"CommonStates", L"Highlighted");
        });
    }

    void ComboBoxInlineModeIntegrationTests::InlineHostFollowsPresenterAndParentSizes()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::ComboBox^ comboBox = nullptr;
        SmallFormFactorParts parts;
        double hostWidthBeforeStretch = 0.0;

        RunOnUIThread([&]()
        {
            comboBox = LoadSmallFormFactorScene(4 /*itemCount*/, 0 /*selectedIndex*/, false /*hostSibling*/);
        });
        WaitForIdle();

        RunOnUIThread([&]()
        {
            parts = GetSmallFormFactorParts(comboBox);

            LOG_OUTPUT(L"Left-aligned without a Width: the host is as wide as the items, which keep their own width.");
            VERIFY_IS_FALSE(comboBox->IsDropDownOpen);
            VERIFY_IS_TRUE(std::isnan(comboBox->Width));
            VerifyDouble(c_itemWidth, parts.host->Width, L"ItemsPresenterHost.Width");
            VERIFY_IS_TRUE(std::isnan(parts.presenter->Width));
            VerifyDouble(c_itemWidth, parts.presenter->ActualWidth, L"ItemsPresenter.ActualWidth");
            VerifyDouble(c_itemWidth, comboBox->ActualWidth, L"ComboBox.ActualWidth");
            VerifyHostClip(parts, c_itemWidth, c_closedHostHeight);
            VerifyClosedInlineLayout(comboBox, parts, OffsetForIndex(0));

            LOG_OUTPUT(L"Widen the FlyoutButton beyond the items: the host parent grows and the items are stretched to it.");
            parts.flyoutButton->Width = c_flyoutButtonWidth * 2;
        });
        WaitForIdle();

        RunOnUIThread([&]()
        {
            const double widenedWidth = c_flyoutButtonWidth * 2;
            VerifyDouble(widenedWidth, comboBox->ActualWidth, L"ComboBox.ActualWidth");
            VerifyDouble(widenedWidth, parts.presenter->Width, L"ItemsPresenter.Width");
            VerifyDouble(widenedWidth, parts.presenter->ActualWidth, L"ItemsPresenter.ActualWidth");
            // The host width after this step is not asserted: ComboBox::OnItemsPresenterSizeChanged guards its host-width
            // update with 'width != DoubleUtil::NaN', which is always true, so the value would depend on that comparison.
            VerifyHostClip(parts, widenedWidth, c_closedHostHeight);
            VerifyClosedInlineLayout(comboBox, parts, OffsetForIndex(0));

            LOG_OUTPUT(L"Stretch the ComboBox: the items follow the host parent and the host's Width is left as it is.");
            hostWidthBeforeStretch = parts.host->Width;
            comboBox->HorizontalAlignment = xaml::HorizontalAlignment::Stretch;
        });
        WaitForIdle();

        RunOnUIThread([&]()
        {
            VerifyDouble(c_rootWidth, comboBox->ActualWidth, L"ComboBox.ActualWidth");
            VerifyDouble(c_rootWidth, parts.presenter->Width, L"ItemsPresenter.Width");
            VerifyDouble(c_rootWidth, parts.presenter->ActualWidth, L"ItemsPresenter.ActualWidth");
            // Both host-width updates are skipped for a stretched ComboBox, independent of the comparison above.
            VerifyDouble(hostWidthBeforeStretch, parts.host->Width, L"ItemsPresenterHost.Width");
            VerifyHostClip(parts, c_rootWidth, c_closedHostHeight);
            VerifyClosedInlineLayout(comboBox, parts, OffsetForIndex(0));
            VERIFY_IS_FALSE(comboBox->IsDropDownOpen);
        });
    }

    void ComboBoxInlineModeIntegrationTests::InlineSelectionChangeWhileClosedUpdatesSelectionBox()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::ComboBox^ comboBox = nullptr;
        SmallFormFactorParts parts;
        DropDownTracker dd;

        RunOnUIThread([&]()
        {
            comboBox = LoadSmallFormFactorScene(4 /*itemCount*/, -1 /*selectedIndex*/, false /*hostSibling*/);
            dd.Attach(comboBox);
        });
        WaitForIdle();

        RunOnUIThread([&]()
        {
            parts = GetSmallFormFactorParts(comboBox);
            VERIFY_IS_NULL(comboBox->SelectionBoxItem);
            VERIFY_IS_NULL(comboBox->SelectionBoxItemTemplate);
            VerifyClosedInlineLayout(comboBox, parts, OffsetForIndex(0));
            VerifyState(comboBox, L"PresenterStates", L"InlinePlaceholder");

            LOG_OUTPUT(L"Select the second item (it has its own ContentTemplate) while closed.");
            comboBox->SelectedIndex = 1;
        });
        WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(4u, comboBox->Items->Size);
            auto secondItem = safe_cast<xaml_controls::ComboBoxItem^>(comboBox->Items->GetAt(1));
            VERIFY_IS_NOT_NULL(secondItem->ContentTemplate);
            VerifyString(L"Two", comboBox->SelectionBoxItem, L"SelectionBoxItem");
            VerifySame(secondItem->ContentTemplate, comboBox->SelectionBoxItemTemplate);
            VerifyClosedInlineLayout(comboBox, parts, OffsetForIndex(1));
            VerifyState(comboBox, L"PresenterStates", L"InlineNormal");

            LOG_OUTPUT(L"Select the third item (no ContentTemplate) while closed.");
            comboBox->SelectedIndex = 2;
        });
        WaitForIdle();

        RunOnUIThread([&]()
        {
            VerifyString(L"Three", comboBox->SelectionBoxItem, L"SelectionBoxItem");
            VERIFY_IS_NULL(comboBox->SelectionBoxItemTemplate);
            VerifyClosedInlineLayout(comboBox, parts, OffsetForIndex(2));
            VerifyState(comboBox, L"PresenterStates", L"InlineNormal");

            LOG_OUTPUT(L"Select the last item while closed.");
            comboBox->SelectedIndex = 3;
        });
        WaitForIdle();

        RunOnUIThread([&]()
        {
            VerifyString(L"Four", comboBox->SelectionBoxItem, L"SelectionBoxItem");
            VERIFY_IS_NULL(comboBox->SelectionBoxItemTemplate);
            VerifyClosedInlineLayout(comboBox, parts, OffsetForIndex(3));

            LOG_OUTPUT(L"Clear the selection while closed.");
            comboBox->SelectedIndex = -1;
        });
        WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_NULL(comboBox->SelectionBoxItem);
            VERIFY_IS_NULL(comboBox->SelectionBoxItemTemplate);
            VerifyClosedInlineLayout(comboBox, parts, OffsetForIndex(0));
            VerifyState(comboBox, L"PresenterStates", L"InlinePlaceholder");
            // Selection changes never open the drop-down.
            VERIFY_IS_FALSE(comboBox->IsDropDownOpen);
            VERIFY_ARE_EQUAL(0, dd->openedCount);
            VERIFY_ARE_EQUAL(0, dd->closedCount);
        });
    }

    void ComboBoxInlineModeIntegrationTests::ItemsCrossingInlineThresholdSwitchPresenterMode()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::ComboBox^ comboBox = nullptr;
        SmallFormFactorParts parts;
        xaml::UIElement^ hostSibling = nullptr;
        DropDownTracker dd;

        RunOnUIThread([&]()
        {
            comboBox = LoadSmallFormFactorScene(4 /*itemCount*/, 1 /*selectedIndex*/, true /*hostSibling*/);
            dd.Attach(comboBox);
        });
        WaitForIdle();

        RunOnUIThread([&]()
        {
            parts = GetSmallFormFactorParts(comboBox);
            hostSibling = dynamic_cast<xaml::UIElement^>(TreeHelper::GetVisualChildByName(comboBox, L"HostSibling"));
            VERIFY_IS_NOT_NULL(hostSibling);
            VERIFY_ARE_EQUAL(2u, parts.host->Children->Size);
            VERIFY_ARE_EQUAL(1, PresenterIndexInHost(parts));
            VerifyState(comboBox, L"PresenterStates", L"InlineNormal");
        });
        dd.SetOpenAndWait(true);

        LOG_OUTPUT(L"Adding a fifth item while open closes the drop-down; the ComboBox stays inline.");
        dd->closed.Reset();
        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(comboBox->IsDropDownOpen);
            VERIFY_ARE_EQUAL(1, dd->openedCount);
            VERIFY_IS_TRUE(CallProduct(L"Append fifth item", [&]() { comboBox->Items->Append(CreateSizedItem(4)); }));
        });
        dd->closed.WaitForDefault();
        WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(5u, comboBox->Items->Size);
            VERIFY_IS_FALSE(comboBox->IsDropDownOpen);
            VERIFY_ARE_EQUAL(1, dd->openedCount);
            VERIFY_ARE_EQUAL(1, dd->closedCount);
            VERIFY_ARE_EQUAL(1, comboBox->SelectedIndex);
            VERIFY_ARE_EQUAL(1, PresenterIndexInHost(parts));
            VerifyClosedInlineLayout(comboBox, parts, OffsetForIndex(1));
            VerifyState(comboBox, L"PresenterStates", L"InlineNormal");

            LOG_OUTPUT(L"Adding a sixth item while closed switches to full mode: the items leave the host.");
            VERIFY_IS_TRUE(CallProduct(L"Append sixth item", [&]() { comboBox->Items->Append(CreateSizedItem(5)); }));
        });
        WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(6u, comboBox->Items->Size);
            VERIFY_IS_FALSE(comboBox->IsDropDownOpen);
            VERIFY_ARE_EQUAL(-1, PresenterIndexInHost(parts));
            VERIFY_ARE_EQUAL(1u, parts.host->Children->Size);
            VerifySame(hostSibling, parts.host->Children->GetAt(0));
            VERIFY_IS_NULL(xaml_media::VisualTreeHelper::GetParent(parts.presenter));
            VERIFY_ARE_EQUAL(1, comboBox->SelectedIndex);
            VerifyString(L"Two", comboBox->SelectionBoxItem, L"SelectionBoxItem");
            VerifyState(comboBox, L"PresenterStates", L"Full");

            LOG_OUTPUT(L"Removing the sixth item switches back to inline mode at the original host index.");
            VERIFY_IS_TRUE(CallProduct(L"Remove sixth item", [&]() { comboBox->Items->RemoveAt(5); }));
        });
        WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(5u, comboBox->Items->Size);
            VERIFY_ARE_EQUAL(2u, parts.host->Children->Size);
            VERIFY_ARE_EQUAL(1, PresenterIndexInHost(parts));
            VerifySame(hostSibling, parts.host->Children->GetAt(0));
            VerifyState(comboBox, L"PresenterStates", L"InlineNormal");
            VerifyClosedInlineLayout(comboBox, parts, OffsetForIndex(1));

            LOG_OUTPUT(L"Switch to full mode again.");
            VERIFY_IS_TRUE(CallProduct(L"Append sixth item", [&]() { comboBox->Items->Append(CreateSizedItem(5)); }));
        });
        WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(6u, comboBox->Items->Size);
            VERIFY_ARE_EQUAL(-1, PresenterIndexInHost(parts));
            VERIFY_ARE_EQUAL(1u, parts.host->Children->Size);
            VerifyState(comboBox, L"PresenterStates", L"Full");

            LOG_OUTPUT(L"Remove the host's other child while in full mode.");
            parts.host->Children->RemoveAt(0);
            VERIFY_ARE_EQUAL(0u, parts.host->Children->Size);
        });
        WaitForIdle();

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"The host now has fewer children than the saved index, so the items are put back at its end.");
            VERIFY_IS_TRUE(CallProduct(L"Items.RemoveAt", [&]() { comboBox->Items->RemoveAt(5); }));
        });
        WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(5u, comboBox->Items->Size);
            VERIFY_ARE_EQUAL(1u, parts.host->Children->Size);
            VERIFY_ARE_EQUAL(0, PresenterIndexInHost(parts));
            VerifySame(parts.host, xaml_media::VisualTreeHelper::GetParent(parts.presenter));
            VerifyState(comboBox, L"PresenterStates", L"InlineNormal");
            VERIFY_ARE_EQUAL(1, comboBox->SelectedIndex);
            VerifyClosedInlineLayout(comboBox, parts, OffsetForIndex(1));
            VERIFY_IS_FALSE(comboBox->IsDropDownOpen);
            // Only the forced close above was reported; switching modes neither opens nor closes the drop-down.
            VERIFY_ARE_EQUAL(1, dd->openedCount);
            VERIFY_ARE_EQUAL(1, dd->closedCount);
        });
    }

    void ComboBoxInlineModeIntegrationTests::RetemplatingInlineComboBoxReleasesSmallFormFactorParts()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::ComboBox^ comboBox = nullptr;
        SmallFormFactorParts parts;
        auto clickCount = std::make_shared<int>(0);
        DropDownTracker dd;
        auto clickRegistration = CreateSafeEventRegistration(xaml_controls::Button, Click);

        RunOnUIThread([&]()
        {
            comboBox = LoadSmallFormFactorScene(4 /*itemCount*/, 0 /*selectedIndex*/, false /*hostSibling*/);
            dd.Attach(comboBox);
        });
        WaitForIdle();

        LOG_OUTPUT(L"Positive control: invoking the FlyoutButton opens the inline ComboBox.");
        RunOnUIThread([&]()
        {
            parts = GetSmallFormFactorParts(comboBox);
            clickRegistration.Attach(parts.flyoutButton, [clickCount]() { ++(*clickCount); });
            VERIFY_IS_TRUE(InvokeButton(parts.flyoutButton));
        });
        dd->opened.WaitForDefault();
        WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(1, *clickCount);
            VERIFY_ARE_EQUAL(1, dd->openedCount);
            VERIFY_IS_TRUE(comboBox->IsDropDownOpen);
            VerifyState(comboBox, L"DropDownStates", L"Opened");
        });
        dd.SetOpenAndWait(false);

        LOG_OUTPUT(L"Retemplate with the default ComboBox template.");
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(1, dd->closedCount);
            VERIFY_IS_TRUE(CallProduct(L"Clear Template", [&]() { comboBox->ClearValue(xaml_controls::Control::TemplateProperty); }));
        });
        WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_NULL(TreeHelper::GetVisualChildByName(comboBox, L"FlyoutButton"));
            VERIFY_IS_NULL(TreeHelper::GetVisualChildByName(comboBox, L"ItemsPresenterHost"));
            VERIFY_IS_NOT_NULL(TreeHelper::GetVisualChildByName(comboBox, L"Popup"));
            VERIFY_IS_FALSE(comboBox->IsDropDownOpen);
            VERIFY_ARE_EQUAL(0, comboBox->SelectedIndex);
            VerifyString(L"One", comboBox->SelectionBoxItem, L"SelectionBoxItem");

            LOG_OUTPUT(L"Invoking the old template's FlyoutButton still clicks it, but no longer opens the ComboBox.");
            VERIFY_IS_TRUE(InvokeButton(parts.flyoutButton));
            VERIFY_ARE_EQUAL(2, *clickCount);
            VERIFY_IS_FALSE(comboBox->IsDropDownOpen);
        });
        WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_FALSE(comboBox->IsDropDownOpen);
            VERIFY_ARE_EQUAL(1, dd->openedCount);
            LOG_OUTPUT(L"The retemplated ComboBox opens its regular popup.");
        });
        dd.SetOpenAndWait(true);

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(2, dd->openedCount);
            auto popup = dynamic_cast<xaml_primitives::Popup^>(TreeHelper::GetVisualChildByName(comboBox, L"Popup"));
            VERIFY_IS_NOT_NULL(popup);
            VERIFY_IS_TRUE(popup->IsOpen);
        });
        dd.SetOpenAndWait(false);

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(2, dd->closedCount);
            VERIFY_IS_FALSE(comboBox->IsDropDownOpen);
            auto popup = dynamic_cast<xaml_primitives::Popup^>(TreeHelper::GetVisualChildByName(comboBox, L"Popup"));
            VERIFY_IS_NOT_NULL(popup);
            VERIFY_IS_FALSE(popup->IsOpen);
            VERIFY_ARE_EQUAL(2, *clickCount);
        });
    }

    void ComboBoxInlineModeIntegrationTests::FullModeTemplateOpensListPickerAndCancelsOnClose()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::ComboBox^ comboBox = nullptr;
        SmallFormFactorParts parts;
        DropDownTracker dd;

        RunOnUIThread([&]()
        {
            comboBox = LoadSmallFormFactorScene(6 /*itemCount*/, 1 /*selectedIndex*/, false /*hostSibling*/);
            dd.Attach(comboBox);
        });
        WaitForIdle();

        RunOnUIThread([&]()
        {
            parts = GetSmallFormFactorParts(comboBox);
            VERIFY_ARE_EQUAL(6u, comboBox->Items->Size);
            VerifyState(comboBox, L"PresenterStates", L"Full");
            VERIFY_IS_NULL(TreeHelper::GetVisualChildByTypeFromOpenPopups<xaml_controls::ListPickerFlyoutPresenter>(comboBox));
        });
        dd.SetOpenAndWait(true);

        RunOnUIThread([&]()
        {
            LOG_OUTPUT(L"Full mode shows the items in a ListPickerFlyout instead of in place.");
            VERIFY_ARE_EQUAL(1, dd->openedCount);
            VERIFY_ARE_EQUAL(0, dd->closedCount);
            VERIFY_IS_TRUE(comboBox->IsDropDownOpen);
            VERIFY_IS_NOT_NULL(TreeHelper::GetVisualChildByTypeFromOpenPopups<xaml_controls::ListPickerFlyoutPresenter>(comboBox));
            VERIFY_ARE_EQUAL(-1, PresenterIndexInHost(parts));
            VERIFY_ARE_EQUAL(1, comboBox->SelectedIndex);
            VerifyState(comboBox, L"PresenterStates", L"Full");
        });

        LOG_OUTPUT(L"Closing the ComboBox programmatically cancels the picker.");
        dd.SetOpenAndWait(false);

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(1, dd->openedCount);
            VERIFY_ARE_EQUAL(1, dd->closedCount);
            VERIFY_IS_FALSE(comboBox->IsDropDownOpen);
            VERIFY_IS_NULL(TreeHelper::GetVisualChildByTypeFromOpenPopups<xaml_controls::ListPickerFlyoutPresenter>(comboBox));
            VERIFY_ARE_EQUAL(1, comboBox->SelectedIndex);
            VerifyString(L"Two", comboBox->SelectionBoxItem, L"SelectionBoxItem");
            VerifyState(comboBox, L"PresenterStates", L"Full");
        });
        WaitForIdle();

        RunOnUIThread([&]()
        {
            // A canceled picker completes only once.
            VERIFY_ARE_EQUAL(1, dd->closedCount);
            VERIFY_ARE_EQUAL(1, dd->openedCount);
        });

        LOG_OUTPUT(L"Picking an item in the reopened picker selects it and closes the ComboBox.");
        dd.SetOpenAndWait(true);
        xaml::FrameworkElement^ fourthItem = nullptr;
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(2, dd->openedCount);
            auto presenter = TreeHelper::GetVisualChildByTypeFromOpenPopups<xaml_controls::ListPickerFlyoutPresenter>(comboBox);
            VERIFY_IS_NOT_NULL(presenter);
            auto list = presenter ? TreeHelper::GetVisualChildByType<xaml_controls::ListView>(presenter) : nullptr;
            VERIFY_IS_NOT_NULL(list);
            fourthItem = list ? dynamic_cast<xaml::FrameworkElement^>(list->ContainerFromIndex(3)) : nullptr;
            VERIFY_IS_NOT_NULL(fourthItem);
        });
        if (fourthItem == nullptr)
        {
            return;
        }

        dd->closed.Reset();
        TestServices::InputHelper->LeftMouseClick(fourthItem);
        dd->closed.WaitForDefault();
        WaitForIdle();
        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(2, dd->openedCount);
            VERIFY_ARE_EQUAL(2, dd->closedCount);
            VERIFY_IS_FALSE(comboBox->IsDropDownOpen);
            VERIFY_IS_NULL(TreeHelper::GetVisualChildByTypeFromOpenPopups<xaml_controls::ListPickerFlyoutPresenter>(comboBox));
            VERIFY_ARE_EQUAL(3, comboBox->SelectedIndex);
            VerifyString(L"Four", comboBox->SelectionBoxItem, L"SelectionBoxItem");
        });
    }

} } } } } }
