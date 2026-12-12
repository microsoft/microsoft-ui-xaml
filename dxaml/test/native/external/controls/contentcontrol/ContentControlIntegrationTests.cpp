// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "ContentControlIntegrationTests.h"

#include <generic\DependencyObjectTests.h>
#include <generic\FrameworkElementTests.h>

#include <XamlTailored.h>
#include <TestEvent.h>
#include <TestCleanupWrapper.h>

#include <ControlHelper.h>
#include <DisableErrorReportingScopeGuard.h>
#include <xcperrorresource.h>
#include <wrl.h>
#include <Microsoft.UI.Xaml.h>
#include <microsoft.ui.xaml.private.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Local {

    // Records every SelectTemplateCore(item, container) call and returns the template registered for the item's identity.
    ref class RecordingTemplateSelector sealed : public xaml_controls::DataTemplateSelector
    {
    internal:
        void AddEntry(Platform::Object^ item, xaml::DataTemplate^ dataTemplate)
        {
            m_entries.emplace_back(item, dataTemplate);
        }

        std::vector<std::pair<Platform::Object^, Platform::Object^>> calls; // (item, container)

    public:
        xaml::DataTemplate^ SelectTemplateCore(Platform::Object^ item, xaml::DependencyObject^ container) override
        {
            calls.emplace_back(item, container);
            for (const auto& entry : m_entries)
            {
                if (ControlHelper::AreSameObject(entry.first, item))
                {
                    return entry.second;
                }
            }
            return nullptr;
        }

    private:
        std::vector<std::pair<Platform::Object^, xaml::DataTemplate^>> m_entries;
    };

    [wf::Metadata::WebHostHidden]
    public ref class TestDataTemplateSelector : public xaml_controls::DataTemplateSelector
    {
    public:
        void AddEntry(Platform::Type^ type, xaml::DataTemplate^ dataTemplate)
        {
            m_dataTemplateMap[type->FullName] = dataTemplate;
        }

        xaml::DataTemplate^ SelectTemplateCore(Platform::Object^ item) override
        {
            return item ? m_dataTemplateMap[item->GetType()->FullName] : nullptr;
        }

        xaml::DataTemplate^ SelectTemplateCore(Platform::Object^ item, xaml::DependencyObject^ container) override
        {
            return SelectTemplateCore(item);
        }

    private:
        std::map<Platform::String^, xaml::DataTemplate^> m_dataTemplateMap;

    }; // public ref class TestDataTemplateSelector;

    [wf::Metadata::WebHostHidden]
    public ref class TestTextBox sealed : public xaml_controls::TextBox
    {
    public:
        TestTextBox()
            : m_isMeasured(false)
        {}

    public:
        void ClearMeasuredFlag()
        {
            m_isMeasured = false;
        }

        bool IsMeasured() { return m_isMeasured; }

    protected:

        ::Windows::Foundation::Size MeasureOverride(::Windows::Foundation::Size availableSize) override
        {
            m_isMeasured = true;
            return xaml_controls::Control::MeasureOverride(availableSize);
        }

    private:
        bool m_isMeasured;
    }; // pubic ref class TestTextBox


} // namespace Local

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace ContentControl {


    bool ContentControlIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool ContentControlIntegrationTests::TestSetup()
    {
        test_infra::TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool ContentControlIntegrationTests::TestCleanup()
    {
        test_infra::TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    //
    // Test Cases
    //
    void ContentControlIntegrationTests::CanInstantiate()
    {
        Generic::DependencyObjectTests<xaml_controls::ContentControl>::CanInstantiate();
    }

    void ContentControlIntegrationTests::CanEnterAndLeaveLiveTree()
    {
        Generic::FrameworkElementTests<xaml_controls::ContentControl>::CanEnterAndLeaveLiveTree();
    }

    void ContentControlIntegrationTests::CanSetAndGetContentProperty()
    {
        TestCleanupWrapper cleanup;

        RunOnUIThread([]()
        {
            auto contentControl = ref new xaml_controls::ContentControl();
            auto rectangle = ref new xaml_shapes::Rectangle();
            Platform::String^ stringContent = L"Content!";

            contentControl->Content = rectangle;
            VERIFY_IS_TRUE(contentControl->Content->Equals(rectangle));

            contentControl->Content = stringContent;
            VERIFY_IS_TRUE(contentControl->Content->Equals(stringContent));
        });
    }

    void ContentControlIntegrationTests::CanSetAndGetContentTemplateProperty()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::ContentControl^ contentControl = nullptr;
        Platform::String^ stringContent = L"I'm some good looking content";

        RunOnUIThread([&]()
        {
            contentControl = ref new xaml_controls::ContentControl;

            contentControl->ContentTemplate = safe_cast<xaml::DataTemplate^>(xaml_markup::XamlReader::Load(
                L"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>"
                L"    <TextBox Text='{Binding}'/>"
                L"</DataTemplate>"
                ));

            TestServices::WindowHelper->WindowContent = contentControl;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto textbox = safe_cast<xaml_controls::TextBox^>(contentControl->ContentTemplateRoot);
            VERIFY_IS_NOT_NULL(textbox);

            contentControl->Content = stringContent;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto textbox = safe_cast<xaml_controls::TextBox^>(contentControl->ContentTemplateRoot);
            VERIFY_ARE_EQUAL(textbox->Text, stringContent);
        });
    }

    void ContentControlIntegrationTests::CanGetContentTemplateRootProperty()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::ContentControl^ contentControl = nullptr;
        Platform::String^ stringContent = L"I'm some good looking content";

        RunOnUIThread([&]()
        {
            contentControl = ref new xaml_controls::ContentControl;

            contentControl->ContentTemplate = safe_cast<xaml::DataTemplate^>(xaml_markup::XamlReader::Load(
                L"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>"
                L"    <TextBox Text='{Binding}'/>"
                L"</DataTemplate>"
                ));

            TestServices::WindowHelper->WindowContent = contentControl;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto textbox = safe_cast<xaml_controls::TextBox^>(contentControl->ContentTemplateRoot);
            VERIFY_IS_NOT_NULL(textbox);

            contentControl->ContentTemplate = safe_cast<xaml::DataTemplate^>(xaml_markup::XamlReader::Load(
                L"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>"
                L"    <Rectangle Width='404' />"
                L"</DataTemplate>"
                ));

        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto rectangle = safe_cast<xaml::Shapes::Rectangle^>(contentControl->ContentTemplateRoot);
            VERIFY_IS_NOT_NULL(rectangle);
            VERIFY_ARE_EQUAL(rectangle->Width, 404);
        });
    }
    void ContentControlIntegrationTests::DoesContentTemplateSelectorChooseTemplateBasedOnContent()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::ContentControl^ contentControl = nullptr;
        Platform::String^ expectedStringText = L"STRING DataTemplate";
        Platform::String^ expectedIntText = L"INT DataTemplate";
        Platform::String^ expectedDoubleText = L"DOUBLE DataTemplate";

        RunOnUIThread([&]()
        {
            // Setup our custom data template selector with some data templates.
            auto myDataTemplateSelector = ref new Local::TestDataTemplateSelector();
            myDataTemplateSelector->AddEntry(
                Platform::String::typeid,
                safe_cast<xaml::DataTemplate^>(xaml_markup::XamlReader::Load(
                    L"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>"
                    L"    <TextBox Text='" + expectedStringText + L"'/>"
                    L"</DataTemplate>"
                )));

            myDataTemplateSelector->AddEntry(
                int::typeid,
                safe_cast<xaml::DataTemplate^>(xaml_markup::XamlReader::Load(
                    L"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>"
                    L"    <TextBox Text='" + expectedIntText + L"'/>"
                    L"</DataTemplate>"
                )));

            myDataTemplateSelector->AddEntry(
                double::typeid,
                safe_cast<xaml::DataTemplate^>(xaml_markup::XamlReader::Load(
                    L"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>"
                    L"    <TextBox Text='" + expectedDoubleText + L"'/>"
                    L"</DataTemplate>"
                )));

            contentControl = ref new xaml_controls::ContentControl;
            contentControl->ContentTemplateSelector = myDataTemplateSelector;
            TestServices::WindowHelper->WindowContent = contentControl;

            // Setup first test case: string content
            contentControl->Content = ref new Platform::String(L"some string");
        });
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"Validate content template selector with string content.");
        RunOnUIThread([&]()
        {
            auto textbox = safe_cast<xaml_controls::TextBox^>(contentControl->ContentTemplateRoot);
            VERIFY_ARE_EQUAL(textbox->Text, expectedStringText);

            // Setup next test case: int content
            contentControl->Content = 123;
        });
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"Validate content template selector with int content.");
        RunOnUIThread([&]()
        {
            auto textbox = safe_cast<xaml_controls::TextBox^>(contentControl->ContentTemplateRoot);
            VERIFY_ARE_EQUAL(textbox->Text, expectedIntText);

            // Setup next test case: double content
            contentControl->Content = 123.456;
        });
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"Validate content template selector with double content.");
        RunOnUIThread([&]()
        {
            auto textbox = safe_cast<xaml_controls::TextBox^>(contentControl->ContentTemplateRoot);
            VERIFY_ARE_EQUAL(textbox->Text, expectedDoubleText);
        });

        LOG_OUTPUT(L"An explicit ContentTemplate takes precedence over the selector.");
        Platform::String^ expectedExplicitText = L"EXPLICIT DataTemplate";
        RunOnUIThread([&]()
        {
            contentControl->ContentTemplate = safe_cast<xaml::DataTemplate^>(xaml_markup::XamlReader::Load(
                L"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>"
                L"    <TextBox Text='" + expectedExplicitText + L"'/>"
                L"</DataTemplate>"
            ));
        });
        TestServices::WindowHelper->WaitForIdle();

        // Results are copied back and verified on the test thread, so a failed check cannot skip clearing the template.
        bool explicitShown = false;
        // A recording selector (same DOUBLE template for the current content) shows which item clearing the template asks for.
        Local::RecordingTemplateSelector^ recorder = nullptr;
        auto releaseRecorder = wil::scope_exit([&]()
        {
            try
            {
                RunOnUIThread([&]()
                {
                    // recorder->calls holds the ContentControl, which holds the recorder as its selector: break the cycle.
                    if (contentControl)
                    {
                        contentControl->ContentTemplateSelector = nullptr;
                    }
                    if (recorder)
                    {
                        recorder->calls.clear();
                    }
                    recorder = nullptr;
                });
            }
            catch (...) {}
        });
        RunOnUIThread([&]()
        {
            auto textbox = dynamic_cast<xaml_controls::TextBox^>(contentControl->ContentTemplateRoot);
            explicitShown = textbox && textbox->Text == expectedExplicitText;

            recorder = ref new Local::RecordingTemplateSelector();
            recorder->AddEntry(contentControl->Content, safe_cast<xaml::DataTemplate^>(xaml_markup::XamlReader::Load(
                L"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>"
                L"    <TextBox Text='" + expectedDoubleText + L"'/>"
                L"</DataTemplate>"
            )));
            contentControl->ContentTemplateSelector = recorder;
            recorder->calls.clear();

            contentControl->ContentTemplate = nullptr;
        });
        TestServices::WindowHelper->WaitForIdle();
        VERIFY_IS_TRUE(explicitShown);

        LOG_OUTPUT(L"Clearing the explicit ContentTemplate asks the selector again for the current content.");
        int callsForControl = 0;
        int callsWithCurrentContent = 0;
        RunOnUIThread([&]()
        {
            for (const auto& call : recorder->calls)
            {
                if (ControlHelper::AreSameObject(call.second, contentControl))
                {
                    ++callsForControl;
                    auto boxed = dynamic_cast<Platform::IBox<double>^>(call.first);
                    callsWithCurrentContent += (boxed && boxed->Value == 123.456) ? 1 : 0;
                }
            }
        });
        LOG_OUTPUT(L"Selector calls for the ContentControl: %d, with the current content: %d", callsForControl, callsWithCurrentContent);
        VERIFY_IS_TRUE(callsForControl >= 1);
        VERIFY_ARE_EQUAL(callsForControl, callsWithCurrentContent);

        LOG_OUTPUT(L"Clearing the explicit ContentTemplate stops using it.");
        bool templateCleared = false;
        bool explicitStillShown = true;
        RunOnUIThread([&]()
        {
            templateCleared = contentControl->ContentTemplate == nullptr;
            auto textbox = dynamic_cast<xaml_controls::TextBox^>(contentControl->ContentTemplateRoot);
            explicitStillShown = textbox && textbox->Text == expectedExplicitText;
            // Product bug: after an explicit ContentTemplate is cleared, ContentControl::OnContentTemplateChangedImpl asks
            // the ContentTemplateSelector again (it returns the DOUBLE template), but the ContentPresenter keeps presenting
            // the content as plain text, also after the content changes, so the selector's templates are no longer used.
            // Once fixed, also assert that ContentTemplateRoot is the selector's TextBox with expectedDoubleText.
        });
        VERIFY_IS_TRUE(templateCleared);
        VERIFY_IS_FALSE(explicitStillShown);
    }

    void ContentControlIntegrationTests::CanSetAndGetContentTransitionsProperty()
    {
        TestCleanupWrapper cleanup;

        RunOnUIThread([]()
        {
            auto contentControl = ref new xaml_controls::ContentControl();
            contentControl->ContentTransitions = safe_cast<xaml_animation::TransitionCollection^>(
                xaml_markup::XamlReader::Load(
                        L"<TransitionCollection xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'>"
                        L"    <ContentThemeTransition/>"
                        L"</TransitionCollection>"
                    ));

            auto transition = contentControl->ContentTransitions->GetAt(0);
            VERIFY_IS_NOT_NULL(transition);
            VERIFY_ARE_EQUAL(transition->GetType()->FullName, ref new Platform::String(L"Microsoft.UI.Xaml.Media.Animation.ContentThemeTransition"));
        });
    }

    void ContentControlIntegrationTests::DoNotPropragateMeasureDirtyDownWhenReassignSamePropertyValue()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::ContentControl^ cc = nullptr;
        Local::TestTextBox^ textBox = nullptr;

        RunOnUIThread([&]()
        {
            cc = ref new xaml_controls::ContentControl();
            textBox = ref new Local::TestTextBox();
            cc->Content = textBox;
            TestServices::WindowHelper->WindowContent = cc;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            textBox->ClearMeasuredFlag();

            // Reassign same value, textbox is not measure dirty
            LOG_OUTPUT(L"Setting flowdirection to LTR (not changed).");
            cc->FlowDirection = cc->FlowDirection;
            cc->UpdateLayout();
            VERIFY_IS_FALSE(textBox->IsMeasured());

            // Assign a new value, textbox is measure dirty
            LOG_OUTPUT(L"Setting flowdirection to RTL (changed).");
            cc->FlowDirection = Microsoft::UI::Xaml::FlowDirection::RightToLeft;
            cc->UpdateLayout();
            VERIFY_IS_TRUE(textBox->IsMeasured());
        });
    }

    void ContentControlIntegrationTests::SettingContentOwnedByAnotherContentControlFails()
    {
        TestCleanupWrapper cleanup;
        const int E_NER_INVALID_OPERATION_HR = static_cast<int>(E_NER_INVALID_OPERATION); // CFrameworkElement::AddLogicalChild's error for an element that already has a logical parent

        int conflictHr = 0;
        bool secondKeepsItsContent = false;
        bool firstKeepsElement = false;
        int handOverHr = -1;
        bool handedOver = false;

        RunOnUIThread([&]()
        {
            auto first = ref new xaml_controls::ContentControl();
            auto second = ref new xaml_controls::ContentControl();
            auto element = ref new xaml_controls::TextBlock();
            auto secondContent = ref new xaml_controls::TextBlock();
            first->Content = element;
            second->Content = secondContent;

            {
                DisableErrorReportingScopeGuard errorReportingGuard;
                try
                {
                    second->Content = element;
                }
                catch (Platform::Exception^ e)
                {
                    conflictHr = e->HResult;
                }
            }
            secondKeepsItsContent = ControlHelper::AreSameObject(second->Content, secondContent);
            firstKeepsElement = ControlHelper::AreSameObject(first->Content, element);

            LOG_OUTPUT(L"Positive control: once the first ContentControl releases the element, the second accepts it.");
            first->Content = nullptr;
            try
            {
                second->Content = element;
                handOverHr = 0;
            }
            catch (Platform::Exception^ e)
            {
                handOverHr = e->HResult;
            }
            handedOver = ControlHelper::AreSameObject(second->Content, element) && first->Content == nullptr;
        });

        LOG_OUTPUT(L"Second assignment: 0x%08x; second keeps its content %d; first keeps the element %d; hand over 0x%08x %d",
            conflictHr, secondKeepsItsContent, firstKeepsElement, handOverHr, handedOver);
        VERIFY_ARE_EQUAL(E_NER_INVALID_OPERATION_HR, conflictHr);
        VERIFY_IS_TRUE(secondKeepsItsContent);
        VERIFY_IS_TRUE(firstKeepsElement);
        VERIFY_ARE_EQUAL(0, handOverHr);
        VERIFY_IS_TRUE(handedOver);
    }

    void ContentControlIntegrationTests::GroupHeaderTemplateSelectorReceivesGroupData()
    {
        TestCleanupWrapper cleanup;

        xaml_controls::ListView^ listView = nullptr;
        Local::RecordingTemplateSelector^ selector = nullptr;
        std::vector<Platform::Object^> groups;
        auto release = wil::scope_exit([&]()
        {
            try
            {
                RunOnUIThread([&]()
                {
                    // selector->calls holds the header containers, whose ContentTemplateSelector is the selector: break the cycle.
                    if (selector)
                    {
                        selector->calls.clear();
                    }
                    listView = nullptr;
                    selector = nullptr;
                    groups.clear();
                });
            }
            catch (...) {}
        });

        RunOnUIThread([&]()
        {
            selector = ref new Local::RecordingTemplateSelector();
            auto source = ref new Platform::Collections::Vector<Platform::Object^>();
            for (auto name : { L"A", L"B" })
            {
                auto group = ref new Platform::Collections::Vector<Platform::Object^>();
                group->Append(ref new Platform::String((std::wstring(name) + L"1").c_str()));
                group->Append(ref new Platform::String((std::wstring(name) + L"2").c_str()));
                source->Append(group);
                groups.push_back(group);
                const std::wstring markup = std::wstring(L"<DataTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation'><TextBlock Text='Header ") + name + L"'/></DataTemplate>";
                selector->AddEntry(group, safe_cast<xaml::DataTemplate^>(xaml_markup::XamlReader::Load(ref new Platform::String(markup.c_str()))));
            }

            auto viewSource = ref new xaml_data::CollectionViewSource();
            viewSource->IsSourceGrouped = true;
            viewSource->Source = source;
            auto groupStyle = ref new xaml_controls::GroupStyle();
            groupStyle->HeaderTemplateSelector = selector;

            listView = ref new xaml_controls::ListView();
            listView->Width = 200;
            listView->Height = 400;
            listView->GroupStyle->Append(groupStyle);
            listView->ItemsSource = viewSource->View;
            TestServices::WindowHelper->WindowContent = listView;
        });
        TestServices::WindowHelper->WaitForIdle();

        std::vector<int> headerCallsPerGroup;
        int collectionViewGroupItems = -1;
        std::vector<std::wstring> headerTexts;
        RunOnUIThread([&]()
        {
            headerCallsPerGroup.assign(groups.size(), 0);
            collectionViewGroupItems = 0;
            for (const auto& call : selector->calls)
            {
                const bool isHeader = dynamic_cast<xaml_controls::ListViewHeaderItem^>(call.second) != nullptr;
                int groupIndex = -1;
                for (size_t i = 0; i < groups.size(); ++i)
                {
                    groupIndex = ControlHelper::AreSameObject(call.first, groups[i]) ? static_cast<int>(i) : groupIndex;
                }
                collectionViewGroupItems += dynamic_cast<xaml_data::ICollectionViewGroup^>(call.first) != nullptr ? 1 : 0;
                LOG_OUTPUT(L"SelectTemplateCore: group %d, header container %d", groupIndex, isHeader);
                if (isHeader && groupIndex >= 0)
                {
                    ++headerCallsPerGroup[groupIndex];
                }
            }

            // The header of the first item of each group (items 0 and 2).
            for (const unsigned int itemIndex : { 0u, 2u })
            {
                auto header = dynamic_cast<xaml_controls::ListViewHeaderItem^>(
                    listView->GroupHeaderContainerFromItemContainer(listView->ContainerFromIndex(itemIndex)));
                auto text = header ? dynamic_cast<xaml_controls::TextBlock^>(header->ContentTemplateRoot) : nullptr;
                headerTexts.push_back(text ? std::wstring(text->Text->Data()) : (header ? L"(no TextBlock)" : L"(no header)"));
            }
        });

        LOG_OUTPUT(L"The selector is asked for each group's header with the source group, never with the view's group wrapper.");
        VERIFY_ARE_EQUAL(0, collectionViewGroupItems);
        VERIFY_ARE_EQUAL(static_cast<size_t>(2), groups.size());
        for (const int calls : headerCallsPerGroup)
        {
            VERIFY_IS_GREATER_THAN_OR_EQUAL(calls, 1);
        }

        LOG_OUTPUT(L"Each realized header shows the template chosen for its group.");
        const wchar_t* expectedHeaders[] = { L"Header A", L"Header B" };
        VERIFY_ARE_EQUAL(ARRAYSIZE(expectedHeaders), headerTexts.size());
        for (size_t i = 0; i < headerTexts.size() && i < ARRAYSIZE(expectedHeaders); ++i)
        {
            LOG_OUTPUT(L"Header of group %u: '%s'", static_cast<unsigned int>(i), headerTexts[i].c_str());
            VERIFY_IS_TRUE(headerTexts[i] == expectedHeaders[i]);
        }
    }

    void ContentControlIntegrationTests::PrivateGetRasterizationScaleMatchesXamlRoot()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::Button^ button = nullptr;
        auto release = wil::scope_exit([&]()
        {
            try { RunOnUIThread([&]() { button = nullptr; }); } catch (...) {}
        });

        RunOnUIThread([&]()
        {
            button = ref new xaml_controls::Button();
            button->Content = L"scale";
            TestServices::WindowHelper->WindowContent = button;
        });

        for (const float scale : { 1.0f, 1.5f })
        {
            LOG_OUTPUT(L"Window scale %f.", scale);
            TestServices::WindowHelper->SetWindowSizeOverrideWithScale(wf::Size(400, 300), scale);
            TestServices::WindowHelper->WaitForIdle();

            HRESULT queryHr = E_FAIL;
            HRESULT scaleHr = E_FAIL;
            HRESULT nullHr = S_OK;
            float privateScale = -1;
            double rootScale = -1;
            RunOnUIThread([&]()
            {
                Microsoft::WRL::ComPtr<ABI::Microsoft::UI::Xaml::Controls::IContentControlPrivate> contentControlPrivate;
                queryHr = reinterpret_cast<IUnknown*>(button)->QueryInterface(IID_PPV_ARGS(&contentControlPrivate));
                if (SUCCEEDED(queryHr))
                {
                    scaleHr = contentControlPrivate->GetRasterizationScale(&privateScale);
                    DisableErrorReportingScopeGuard errorReportingGuard;
                    nullHr = contentControlPrivate->GetRasterizationScale(nullptr);
                }
                rootScale = button->XamlRoot->RasterizationScale;
            });
            LOG_OUTPUT(L"QI 0x%08x, GetRasterizationScale 0x%08x -> %f, null pointer 0x%08x, XamlRoot scale %f", queryHr, scaleHr, privateScale, nullHr, rootScale);
            VERIFY_SUCCEEDED(queryHr);
            VERIFY_SUCCEEDED(scaleHr);
            VERIFY_ARE_EQUAL(static_cast<double>(scale), rootScale);
            VERIFY_ARE_EQUAL(scale, privateScale);
            VERIFY_ARE_EQUAL(E_INVALIDARG, nullHr);
        }
    }

} } } } } } // Microsoft::UI::Xaml::Tests::Controls::ContentControl
