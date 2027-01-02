// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "FrameCoverageIntegrationTests.h"

#include <XamlTailored.h>
#include <TestEvent.h>
#include <TestCleanupWrapper.h>
#include <TreeHelper.h>
#include <DisableErrorReportingScopeGuard.h>
#include <FirstTestPage.h>
#include <SecondTestPage.h>
#include <ThirdTestPage.h>
#include "CustomTypes.XamlTypeInfo.g.h"

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace FrameCoverageIntegrationTestsTypes {

    enum class PageCallKind { NavigatedTo, NavigatedFrom, NavigatingFrom };

    struct PageCall
    {
        int pageId;
        PageCallKind kind;
        xaml_navigation::NavigationMode mode;
        std::wstring parameter;
        std::wstring sourcePageTypeName;
    };

    using PageCallLog = std::vector<PageCall>;

    // Set by a test before its pages are created; every page keeps its own reference.
    static std::shared_ptr<PageCallLog> g_pageCallLog;
    static int g_nextPageId = 0;

    static const wchar_t c_recordingPageFullName[] = L"FrameCoverageIntegrationTestsTypes.FrameCovRecordingPage";

    inline std::wstring TypeNameText(wxaml_interop::TypeName type)
    {
        return type.Name == nullptr ? std::wstring() : std::wstring(type.Name->Data(), type.Name->Length());
    }

    inline std::wstring DescribeParameter(Platform::Object^ parameter)
    {
        auto value = dynamic_cast<wf::IPropertyValue^>(parameter);
        if (value == nullptr || value->Type != wf::PropertyType::String)
        {
            return parameter == nullptr ? L"<null>" : L"<not a string>";
        }
        auto text = value->GetString();
        return text == nullptr ? std::wstring() : std::wstring(text->Data(), text->Length());
    }

    // A Page that records its navigation overrides and can cancel in OnNavigatingFrom.
    ref class FrameCovRecordingPage sealed : public xaml_controls::Page
    {
    public:
        FrameCovRecordingPage() : m_log(g_pageCallLog), m_id(++g_nextPageId), m_cancelNavigatingFrom(false) {}

    internal:
        int GetId() { return m_id; }
        void SetCancelNavigatingFrom(bool value) { m_cancelNavigatingFrom = value; }

    protected:
        virtual void OnNavigatedTo(xaml_navigation::NavigationEventArgs^ e) override
        {
            Record(PageCallKind::NavigatedTo, e->NavigationMode, e->Parameter, e->SourcePageType);
            xaml_controls::Page::OnNavigatedTo(e);
        }

        virtual void OnNavigatedFrom(xaml_navigation::NavigationEventArgs^ e) override
        {
            Record(PageCallKind::NavigatedFrom, e->NavigationMode, e->Parameter, e->SourcePageType);
            xaml_controls::Page::OnNavigatedFrom(e);
        }

        virtual void OnNavigatingFrom(xaml_navigation::NavigatingCancelEventArgs^ e) override
        {
            Record(PageCallKind::NavigatingFrom, e->NavigationMode, e->Parameter, e->SourcePageType);
            if (m_cancelNavigatingFrom)
            {
                e->Cancel = true;
            }
            xaml_controls::Page::OnNavigatingFrom(e);
        }

    private:
        void Record(PageCallKind kind, xaml_navigation::NavigationMode mode, Platform::Object^ parameter, wxaml_interop::TypeName sourcePageType)
        {
            if (m_log)
            {
                m_log->push_back({ m_id, kind, mode, DescribeParameter(parameter), TypeNameText(sourcePageType) });
            }
        }

        std::shared_ptr<PageCallLog> m_log;
        int m_id;
        bool m_cancelNavigatingFrom;
    };

    // An app's own transition, with a text that it keeps in the navigation state.
    ref class FrameCovTransitionInfo sealed : public xaml_animation::NavigationTransitionInfo
    {
    internal:
        property Platform::String^ Text;

    protected:
        virtual Platform::String^ GetNavigationStateCore() override { return Text; }
        virtual void SetNavigationStateCore(Platform::String^ navigationState) override { Text = navigationState; }
    };

    // An app's own transition that FrameCovMetadataProvider doesn't know.
    ref class FrameCovUnknownTransitionInfo sealed : public xaml_animation::NavigationTransitionInfo {};

    // Minimal IXamlType: one of the test's types (constructible, has a base type) or its built-in base type.
    ref class FrameCovXamlType sealed : public xaml_markup::IXamlType
    {
    internal:
        FrameCovXamlType(Platform::String^ fullName, wxaml_interop::TypeKind kind, xaml_markup::IXamlType^ baseType, std::function<Platform::Object^()> create)
            : m_fullName(fullName), m_kind(kind), m_baseType(baseType), m_create(create) {}

    public:
        virtual property xaml_markup::IXamlType^ BaseType { xaml_markup::IXamlType^ get() { return m_baseType; } }
        virtual property xaml_markup::IXamlMember^ ContentProperty { xaml_markup::IXamlMember^ get() { return nullptr; } }
        virtual property Platform::String^ FullName { Platform::String^ get() { return m_fullName; } }
        virtual property bool IsArray { bool get() { return false; } }
        virtual property bool IsCollection { bool get() { return false; } }
        virtual property bool IsConstructible { bool get() { return m_baseType != nullptr; } }
        virtual property bool IsDictionary { bool get() { return false; } }
        virtual property bool IsMarkupExtension { bool get() { return false; } }
        virtual property bool IsBindable { bool get() { return false; } }
        virtual property xaml_markup::IXamlType^ ItemType { xaml_markup::IXamlType^ get() { return nullptr; } }
        virtual property xaml_markup::IXamlType^ KeyType { xaml_markup::IXamlType^ get() { return nullptr; } }
        virtual property xaml_markup::IXamlType^ BoxedType { xaml_markup::IXamlType^ get() { return nullptr; } }
        virtual property wxaml_interop::TypeName UnderlyingType { wxaml_interop::TypeName get() { return { m_fullName, m_kind }; } }

        virtual Platform::Object^ ActivateInstance()
        {
            if (m_baseType == nullptr)
            {
                throw ref new Platform::NotImplementedException();
            }
            return m_create();
        }

        virtual xaml_markup::IXamlMember^ GetMember(Platform::String^) { return nullptr; }
        virtual void AddToVector(Platform::Object^, Platform::Object^) { throw ref new Platform::NotImplementedException(); }
        virtual void AddToMap(Platform::Object^, Platform::Object^, Platform::Object^) { throw ref new Platform::NotImplementedException(); }
        virtual void RunInitializer() {}
        virtual Platform::Object^ CreateFromString(Platform::String^) { throw ref new Platform::NotImplementedException(); }

    private:
        Platform::String^ m_fullName;
        wxaml_interop::TypeKind m_kind;
        xaml_markup::IXamlType^ m_baseType;
        std::function<Platform::Object^()> m_create;
    };

    // The custom-types provider of FrameIntegrationTests, extended so a Frame can create FrameCovRecordingPage and
    // FrameCovTransitionInfo by name.
    ref class FrameCovMetadataProvider sealed : public xaml_markup::IXamlMetadataProvider
    {
    public:
        FrameCovMetadataProvider()
            : m_inner(ref new Microsoft::UI::Xaml::Tests::Common::MetadataProvider())
            , m_recordingPageType(MakeType(ref new Platform::String(c_recordingPageFullName), L"Microsoft.UI.Xaml.Controls.Page",
                []() -> Platform::Object^ { return ref new FrameCovRecordingPage(); }))
            , m_transitionInfoType(MakeType(FrameCovTransitionInfo::typeid->FullName, L"Microsoft.UI.Xaml.Media.Animation.NavigationTransitionInfo",
                []() -> Platform::Object^ { return ref new FrameCovTransitionInfo(); }))
        {
        }

        virtual xaml_markup::IXamlType^ GetXamlType(wxaml_interop::TypeName type)
        {
            auto testType = GetTestType(type.Name);
            return testType != nullptr ? testType : m_inner->GetXamlType(type);
        }

        virtual xaml_markup::IXamlType^ GetXamlType(Platform::String^ fullName)
        {
            auto testType = GetTestType(fullName);
            return testType != nullptr ? testType : m_inner->GetXamlType(fullName);
        }

        virtual Platform::Array<xaml_markup::XmlnsDefinition>^ GetXmlnsDefinitions() { return m_inner->GetXmlnsDefinitions(); }

    private:
        static xaml_markup::IXamlType^ MakeType(Platform::String^ fullName, Platform::String^ baseTypeName, std::function<Platform::Object^()> create)
        {
            return ref new FrameCovXamlType(fullName, wxaml_interop::TypeKind::Custom,
                ref new FrameCovXamlType(baseTypeName, wxaml_interop::TypeKind::Metadata, nullptr, nullptr), create);
        }

        xaml_markup::IXamlType^ GetTestType(Platform::String^ name)
        {
            if (name == m_recordingPageType->FullName)
            {
                return m_recordingPageType;
            }
            return name == m_transitionInfoType->FullName ? m_transitionInfoType : nullptr;
        }

        Microsoft::UI::Xaml::Tests::Common::MetadataProvider^ m_inner;
        xaml_markup::IXamlType^ m_recordingPageType;
        xaml_markup::IXamlType^ m_transitionInfoType;
    };
}

using namespace ::Tests::Native::External::Controls::Frame;
using namespace ::FrameCoverageIntegrationTestsTypes;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace Frame {

    using xaml_navigation::NavigationCacheMode;
    using xaml_navigation::NavigationMode;

    namespace
    {
        uintptr_t GetIdentity(Platform::Object^ object)
        {
            Microsoft::WRL::ComPtr<IUnknown> identity;
            return (object != nullptr && SUCCEEDED(reinterpret_cast<IUnknown*>(object)->QueryInterface(IID_PPV_ARGS(&identity))))
                ? reinterpret_cast<uintptr_t>(identity.Get()) : 0;
        }

        bool IsSameObject(Platform::Object^ first, Platform::Object^ second)
        {
            return GetIdentity(first) != 0 && GetIdentity(first) == GetIdentity(second);
        }

        wxaml_interop::TypeName RecordingPageTypeName()
        {
            return { ref new Platform::String(c_recordingPageFullName), wxaml_interop::TypeKind::Custom };
        }

        wxaml_interop::TypeName PageTypeName()
        {
            return { ref new Platform::String(L"Microsoft.UI.Xaml.Controls.Page"), wxaml_interop::TypeKind::Primitive };
        }

        int CountCalls(const std::shared_ptr<PageCallLog>& log, int pageId, PageCallKind kind)
        {
            return static_cast<int>(std::count_if(log->begin(), log->end(),
                [pageId, kind](const PageCall& call) { return call.pageId == pageId && call.kind == kind; }));
        }

        // Last call of the given kind on the page; pageId is -1 when there is none.
        PageCall LastCall(const std::shared_ptr<PageCallLog>& log, int pageId, PageCallKind kind)
        {
            PageCall result = { -1, kind, NavigationMode::New, std::wstring(), std::wstring() };
            for (const auto& call : *log)
            {
                if (call.pageId == pageId && call.kind == kind)
                {
                    result = call;
                }
            }
            return result;
        }

        // Runs a product call (on the UI thread) and returns its failure code instead of letting it escape.
        template <typename TCall>
        HRESULT TryCall(const wchar_t* name, TCall call)
        {
            try
            {
                call();
                return S_OK;
            }
            catch (Platform::Exception^ e)
            {
                LOG_OUTPUT(L"%s threw 0x%08x.", name, e->HResult);
                return e->HResult;
            }
        }

        HRESULT TryNavigate(xaml_controls::Frame^ frame, wxaml_interop::TypeName type, Platform::String^ parameter)
        {
            return TryCall(L"Navigate", [&]()
            {
                const bool result = frame->Navigate(type, parameter);
                LOG_OUTPUT(L"Navigate(%s, %s) returned %d.", type.Name->Data(), parameter->Data(), result ? 1 : 0);
            });
        }

        HRESULT TryGoBack(xaml_controls::Frame^ frame)
        {
            return TryCall(L"GoBack", [frame]() { frame->GoBack(); });
        }

        // Returns null if the markup could not be loaded.
        xaml_controls::ControlTemplate^ LoadFrameTemplate(bool withNavigationParts)
        {
            const std::wstring markup =
                std::wstring(L"<ControlTemplate xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' xmlns:x='http://schemas.microsoft.com/winfx/2006/xaml' TargetType='Frame'><StackPanel>")
                + (withNavigationParts ? L"<Button x:Name='BackButton' Content='Back'/><Button x:Name='ForwardButton' Content='Forward'/>" : L"<Button x:Name='OtherButton' Content='Other'/>")
                + L"<ContentPresenter Content='{TemplateBinding Content}'/></StackPanel></ControlTemplate>";
            xaml_controls::ControlTemplate^ result = nullptr;
            TryCall(L"Loading the Frame template", [&]()
            {
                result = dynamic_cast<xaml_controls::ControlTemplate^>(xaml_markup::XamlReader::Load(ref new Platform::String(markup.c_str())));
            });
            return result;
        }

        bool TryApplyTemplate(xaml_controls::Frame^ frame, xaml_controls::ControlTemplate^ controlTemplate)
        {
            bool applied = false;
            TryCall(L"Applying the template", [&]()
            {
                frame->Template = controlTemplate;
                applied = frame->ApplyTemplate();
            });
            return applied;
        }

        // Clicks a button through its automation peer (ButtonBase.OnClick raises Click synchronously).
        bool InvokeButton(xaml_controls::Button^ button)
        {
            bool invoked = false;
            TryCall(L"Invoking the button", [&]()
            {
                auto provider = dynamic_cast<xaml_automation::Provider::IInvokeProvider^>(
                    xaml_automation_peers::FrameworkElementAutomationPeer::CreatePeerForElement(button));
                if (provider != nullptr)
                {
                    provider->Invoke();
                    invoked = true;
                }
            });
            return invoked;
        }

        // InstanceCounter of a FirstTestPage, or -1 if the object is not one.
        int FirstPageInstanceCounter(Platform::Object^ content)
        {
            auto page = dynamic_cast<FirstTestPage^>(content);
            return page == nullptr ? -1 : page->InstanceCounter;
        }

        // INT_MIN if the value is not an Int32.
        int GetInt32Value(xaml::DependencyObject^ owner, xaml::DependencyProperty^ property)
        {
            auto value = dynamic_cast<wf::IPropertyValue^>(owner->GetValue(property));
            return (value != nullptr && value->Type == wf::PropertyType::Int32) ? value->GetInt32() : INT_MIN;
        }

        // -1 if the value is not a Boolean, otherwise 0 or 1.
        int GetBooleanValue(xaml::DependencyObject^ owner, xaml::DependencyProperty^ property)
        {
            auto value = dynamic_cast<wf::IPropertyValue^>(owner->GetValue(property));
            return (value != nullptr && value->Type == wf::PropertyType::Boolean) ? (value->GetBoolean() ? 1 : 0) : -1;
        }

        // Restores the static state of the custom test pages.
        auto ResetTestPagesOnExit()
        {
            return wil::scope_exit([]()
            {
                FirstTestPage::CacheMode = NavigationCacheMode::Disabled;
                SecondTestPage::CacheMode = NavigationCacheMode::Disabled;
                ThirdTestPage::CacheMode = NavigationCacheMode::Disabled;
                FirstTestPage::Counter = 0;
                SecondTestPage::Counter = 0;
                ThirdTestPage::Counter = 0;
            });
        }

        auto InstallPageCallLog(const std::shared_ptr<PageCallLog>& log)
        {
            g_pageCallLog = log;
            return wil::scope_exit([]() { g_pageCallLog = nullptr; });
        }
    }

    bool FrameCoverageIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool FrameCoverageIntegrationTests::TestSetup()
    {
        test_infra::TestServices::WindowHelper->InitializeXaml(ref new FrameCovMetadataProvider());
        return true;
    }

    bool FrameCoverageIntegrationTests::TestCleanup()
    {
        test_infra::TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    //
    // Test Cases
    //
    void FrameCoverageIntegrationTests::TemplateBackAndForwardButtonsNavigateHistory()
    {
        TestCleanupWrapper cleanup;

        struct NavigatedLog
        {
            int count = 0;
            NavigationMode lastMode = NavigationMode::Refresh;
            std::wstring lastParameter;
        };

        auto log = std::make_shared<NavigatedLog>();
        xaml_controls::Frame^ frame = nullptr;
        xaml_controls::Button^ firstBack = nullptr;
        xaml_controls::Button^ firstForward = nullptr;
        xaml_controls::Button^ secondBack = nullptr;
        xaml_controls::Button^ secondForward = nullptr;

        auto findButton = [&](Platform::String^ name) { return dynamic_cast<xaml_controls::Button^>(TreeHelper::GetVisualChildByName(frame, name)); };

        // UI thread only: Navigated count, last navigation and history.
        auto verifyHistory = [&](int count, NavigationMode mode, const wchar_t* parameter, int backDepth, unsigned int forwardSize)
        {
            VERIFY_ARE_EQUAL(count, log->count);
            VERIFY_ARE_EQUAL(mode, log->lastMode);
            VERIFY_ARE_EQUAL(std::wstring(parameter), log->lastParameter);
            VERIFY_ARE_EQUAL(backDepth, frame->BackStackDepth);
            VERIFY_ARE_EQUAL(forwardSize, frame->ForwardStack->Size);
            VERIFY_ARE_EQUAL(backDepth > 0, frame->CanGoBack);
            VERIFY_ARE_EQUAL(forwardSize > 0, frame->CanGoForward);
        };

        RunOnUIThread([&]()
        {
            frame = ref new xaml_controls::Frame();
            auto firstTemplate = LoadFrameTemplate(true /*withNavigationParts*/);
            frame->Template = firstTemplate;
            frame->Navigated += ref new xaml_navigation::NavigatedEventHandler(
                [log](Platform::Object^, xaml_navigation::NavigationEventArgs^ e)
                {
                    ++log->count;
                    log->lastMode = e->NavigationMode;
                    log->lastParameter = DescribeParameter(e->Parameter);
                });
            TestServices::WindowHelper->WindowContent = frame;
            VERIFY_IS_NOT_NULL(firstTemplate);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            firstBack = findButton(L"BackButton");
            firstForward = findButton(L"ForwardButton");
            VERIFY_IS_NOT_NULL(firstBack);
            VERIFY_IS_NOT_NULL(firstForward);

            VERIFY_SUCCEEDED(TryNavigate(frame, PageTypeName(), L"Page 1"));
            VERIFY_SUCCEEDED(TryNavigate(frame, PageTypeName(), L"Page 2"));
            verifyHistory(2, NavigationMode::New, L"Page 2", 1, 0);
        });
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"Click BackButton, then ForwardButton, of the first template.");
        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(InvokeButton(firstBack));
            verifyHistory(3, NavigationMode::Back, L"Page 1", 0, 1);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(InvokeButton(firstForward));
            verifyHistory(4, NavigationMode::Forward, L"Page 2", 1, 0);
        });
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"Re-template with new BackButton/ForwardButton parts.");
        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(TryApplyTemplate(frame, LoadFrameTemplate(true /*withNavigationParts*/)));
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            secondBack = findButton(L"BackButton");
            secondForward = findButton(L"ForwardButton");
            VERIFY_IS_NOT_NULL(secondBack);
            VERIFY_IS_NOT_NULL(secondForward);
            VERIFY_IS_FALSE(IsSameObject(firstBack, secondBack));
            VERIFY_IS_FALSE(IsSameObject(firstForward, secondForward));

            // The old BackButton is no longer a part: it is clicked but does not navigate back.
            VERIFY_IS_TRUE(InvokeButton(firstBack));
            verifyHistory(4, NavigationMode::Forward, L"Page 2", 1, 0);

            VERIFY_IS_TRUE(InvokeButton(secondBack));
            verifyHistory(5, NavigationMode::Back, L"Page 1", 0, 1);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            // The old ForwardButton does not navigate forward although a forward entry exists.
            VERIFY_IS_TRUE(InvokeButton(firstForward));
            verifyHistory(5, NavigationMode::Back, L"Page 1", 0, 1);

            VERIFY_IS_TRUE(InvokeButton(secondForward));
            verifyHistory(6, NavigationMode::Forward, L"Page 2", 1, 0);
        });
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"Re-template without BackButton/ForwardButton parts.");
        RunOnUIThread([&]()
        {
            VERIFY_IS_TRUE(TryApplyTemplate(frame, LoadFrameTemplate(false /*withNavigationParts*/)));
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_IS_NULL(TreeHelper::GetVisualChildByName(frame, L"BackButton"));

            // No button of a replaced template navigates, although a back entry exists.
            VERIFY_IS_TRUE(InvokeButton(secondBack));
            VERIFY_IS_TRUE(InvokeButton(firstBack));
            verifyHistory(6, NavigationMode::Forward, L"Page 2", 1, 0);
        });
    }

    void FrameCoverageIntegrationTests::SetNavigationStateNavigatesToCurrentEntry()
    {
        TestCleanupWrapper cleanup;
        auto resetPages = ResetTestPagesOnExit();
        auto pageLog = std::make_shared<PageCallLog>();
        auto clearPageLog = InstallPageCallLog(pageLog);

        struct FrameEventLog
        {
            int navigating = 0;
            int navigated = 0;
            NavigationMode lastNavigatedMode = NavigationMode::New;
            std::wstring lastNavigatedParameter;
        };

        auto restoredEvents = std::make_shared<FrameEventLog>();
        xaml_controls::Frame^ sourceFrame = nullptr;
        xaml_controls::Frame^ restoredFrame = nullptr;
        FrameCovRecordingPage^ sourcePage = nullptr;
        FrameCovRecordingPage^ restoredPage = nullptr;
        Platform::String^ state = nullptr;

        const wxaml_interop::TypeName firstPageType = FirstTestPage::typeid;
        const std::wstring firstPageName = TypeNameText(firstPageType);
        const std::wstring recordingPageName = c_recordingPageFullName;

        RunOnUIThread([&]()
        {
            FirstTestPage::CacheMode = NavigationCacheMode::Disabled;
            sourceFrame = ref new xaml_controls::Frame();
            TestServices::WindowHelper->WindowContent = sourceFrame;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_SUCCEEDED(TryNavigate(sourceFrame, firstPageType, L"Beta"));
            VERIFY_SUCCEEDED(TryNavigate(sourceFrame, RecordingPageTypeName(), L"Alpha"));
        });
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"GetNavigationState with a current page.");
        RunOnUIThread([&]()
        {
            sourcePage = dynamic_cast<FrameCovRecordingPage^>(sourceFrame->Content);
            VERIFY_IS_NOT_NULL(sourcePage);
            const int sourceId = sourcePage->GetId();
            VERIFY_ARE_EQUAL(1, CountCalls(pageLog, sourceId, PageCallKind::NavigatedTo));
            VERIFY_ARE_EQUAL(0, CountCalls(pageLog, sourceId, PageCallKind::NavigatedFrom));

            // The string format is internal: only check that it is non-empty and names both entries' page types.
            VERIFY_SUCCEEDED(TryCall(L"GetNavigationState", [&]() { state = sourceFrame->GetNavigationState(); }));
            VERIFY_IS_NOT_NULL(state);
            const std::wstring stateText(state->Data(), state->Length());
            LOG_OUTPUT(L"Navigation state: %s", stateText.c_str());
            VERIFY_IS_FALSE(stateText.empty());
            VERIFY_IS_TRUE(stateText.find(firstPageName) != std::wstring::npos);
            VERIFY_IS_TRUE(stateText.find(recordingPageName) != std::wstring::npos);

            // The current page is told it is navigated away from (Forward, to the suspended app); nothing else changes.
            VERIFY_ARE_EQUAL(1, CountCalls(pageLog, sourceId, PageCallKind::NavigatedFrom));
            const PageCall navigatedFrom = LastCall(pageLog, sourceId, PageCallKind::NavigatedFrom);
            VERIFY_ARE_EQUAL(NavigationMode::Forward, navigatedFrom.mode);
            VERIFY_ARE_EQUAL(std::wstring(L"Alpha"), navigatedFrom.parameter);
            VERIFY_ARE_EQUAL(recordingPageName, navigatedFrom.sourcePageTypeName);
            VERIFY_ARE_EQUAL(0, CountCalls(pageLog, sourceId, PageCallKind::NavigatingFrom));
            VERIFY_ARE_EQUAL(1, CountCalls(pageLog, sourceId, PageCallKind::NavigatedTo));
            VERIFY_IS_TRUE(IsSameObject(sourcePage, sourceFrame->Content));
            VERIFY_ARE_EQUAL(1, sourceFrame->BackStackDepth);
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            restoredFrame = ref new xaml_controls::Frame();
            restoredFrame->Navigating += ref new xaml_navigation::NavigatingCancelEventHandler(
                [restoredEvents](Platform::Object^, xaml_navigation::NavigatingCancelEventArgs^) { ++restoredEvents->navigating; });
            restoredFrame->Navigated += ref new xaml_navigation::NavigatedEventHandler(
                [restoredEvents](Platform::Object^, xaml_navigation::NavigationEventArgs^ e)
                {
                    ++restoredEvents->navigated;
                    restoredEvents->lastNavigatedMode = e->NavigationMode;
                    restoredEvents->lastNavigatedParameter = DescribeParameter(e->Parameter);
                });
            TestServices::WindowHelper->WindowContent = restoredFrame;
        });
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"SetNavigationState(String) on another Frame.");
        RunOnUIThread([&]()
        {
            VERIFY_IS_NOT_NULL(sourcePage);
            VERIFY_IS_NOT_NULL(state);
            VERIFY_SUCCEEDED(TryCall(L"SetNavigationState", [&]() { restoredFrame->SetNavigationState(state); }));

            // The current entry's page is created and becomes the content, with its Frame set.
            restoredPage = dynamic_cast<FrameCovRecordingPage^>(restoredFrame->Content);
            VERIFY_IS_NOT_NULL(restoredPage);
            VERIFY_IS_FALSE(IsSameObject(sourcePage, restoredPage));
            VERIFY_IS_TRUE(IsSameObject(restoredFrame, restoredPage->Frame));
            const int restoredId = restoredPage->GetId();

            // It is told it was navigated to (Back, from the suspended app) with its parameter, but the restore is
            // not a navigation: no Navigating/Navigated and no NavigatingFrom/NavigatedFrom.
            VERIFY_ARE_EQUAL(1, CountCalls(pageLog, restoredId, PageCallKind::NavigatedTo));
            const PageCall navigatedTo = LastCall(pageLog, restoredId, PageCallKind::NavigatedTo);
            VERIFY_ARE_EQUAL(NavigationMode::Back, navigatedTo.mode);
            VERIFY_ARE_EQUAL(std::wstring(L"Alpha"), navigatedTo.parameter);
            VERIFY_ARE_EQUAL(recordingPageName, navigatedTo.sourcePageTypeName);
            VERIFY_ARE_EQUAL(0, CountCalls(pageLog, restoredId, PageCallKind::NavigatedFrom));
            VERIFY_ARE_EQUAL(0, CountCalls(pageLog, restoredId, PageCallKind::NavigatingFrom));
            VERIFY_ARE_EQUAL(0, restoredEvents->navigating);
            VERIFY_ARE_EQUAL(0, restoredEvents->navigated);

            // The source page is not involved.
            VERIFY_ARE_EQUAL(1, CountCalls(pageLog, sourcePage->GetId(), PageCallKind::NavigatedFrom));
            VERIFY_ARE_EQUAL(1, CountCalls(pageLog, sourcePage->GetId(), PageCallKind::NavigatedTo));

            // The history is restored around the current entry.
            VERIFY_ARE_EQUAL(1, restoredFrame->BackStackDepth);
            VERIFY_IS_TRUE(restoredFrame->CanGoBack);
            VERIFY_IS_FALSE(restoredFrame->CanGoForward);
            VERIFY_ARE_EQUAL(0u, restoredFrame->ForwardStack->Size);
            VERIFY_ARE_EQUAL(recordingPageName, TypeNameText(restoredFrame->CurrentSourcePageType));
            VERIFY_ARE_EQUAL(1u, restoredFrame->BackStack->Size);
            if (restoredFrame->BackStack->Size == 1u)
            {
                auto backEntry = restoredFrame->BackStack->GetAt(0);
                VERIFY_ARE_EQUAL(firstPageName, TypeNameText(backEntry->SourcePageType));
                VERIFY_ARE_EQUAL(std::wstring(L"Beta"), DescribeParameter(backEntry->Parameter));
                VERIFY_IS_NULL(backEntry->NavigationTransitionInfo);
            }

            // Round trip: the restored Frame serializes the same state.
            Platform::String^ restoredState = nullptr;
            VERIFY_SUCCEEDED(TryCall(L"GetNavigationState", [&]() { restoredState = restoredFrame->GetNavigationState(); }));
            VERIFY_IS_NOT_NULL(restoredState);
            VERIFY_ARE_EQUAL(state, restoredState);
            VERIFY_ARE_EQUAL(1, CountCalls(pageLog, restoredId, PageCallKind::NavigatedFrom));
        });
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"GoBack on the restored Frame.");
        RunOnUIThread([&]()
        {
            VERIFY_IS_NOT_NULL(restoredPage);
            const int restoredId = restoredPage->GetId();
            VERIFY_SUCCEEDED(TryGoBack(restoredFrame));
            VERIFY_ARE_EQUAL(1, restoredEvents->navigating);
            VERIFY_ARE_EQUAL(1, restoredEvents->navigated);
            VERIFY_ARE_EQUAL(NavigationMode::Back, restoredEvents->lastNavigatedMode);
            VERIFY_ARE_EQUAL(std::wstring(L"Beta"), restoredEvents->lastNavigatedParameter);
            VERIFY_IS_NOT_NULL(dynamic_cast<FirstTestPage^>(restoredFrame->Content));
            VERIFY_ARE_EQUAL(0, restoredFrame->BackStackDepth);
            VERIFY_ARE_EQUAL(1u, restoredFrame->ForwardStack->Size);

            VERIFY_ARE_EQUAL(1, CountCalls(pageLog, restoredId, PageCallKind::NavigatingFrom));
            VERIFY_ARE_EQUAL(2, CountCalls(pageLog, restoredId, PageCallKind::NavigatedFrom));
            VERIFY_ARE_EQUAL(NavigationMode::Back, LastCall(pageLog, restoredId, PageCallKind::NavigatedFrom).mode);

            // A different history (the current entry moved back) serializes differently.
            Platform::String^ stateAfterGoBack = nullptr;
            VERIFY_SUCCEEDED(TryCall(L"GetNavigationState", [&]() { stateAfterGoBack = restoredFrame->GetNavigationState(); }));
            VERIFY_IS_NOT_NULL(stateAfterGoBack);
            VERIFY_ARE_NOT_EQUAL(state, stateAfterGoBack);
        });
    }

    void FrameCoverageIntegrationTests::NavigatedHandlerFailureRestoresPreviousContent()
    {
        TestCleanupWrapper cleanup;
        // The Navigated handler's failure is reported to NavigationFailed; keep stack printing quiet.
        DisableErrorReportingScopeGuard disableErrors;
        auto resetPages = ResetTestPagesOnExit();

        // Index 0/1: the first/second NavigationFailed handler.
        struct FailureLog
        {
            int navigatedCount = 0;
            int failedCount[2] = {};
            std::wstring failedSourcePageType[2];
            int failedHResult[2] = {};
            uintptr_t failedSender[2] = {};
            int unhandledCount = 0;
        };

        auto log = std::make_shared<FailureLog>();
        auto throwOnNavigated = std::make_shared<bool>(false);
        auto handleFailure = std::make_shared<bool>(true);
        xaml_controls::Frame^ frame = nullptr;
        Platform::Object^ firstPage = nullptr;
        wf::EventRegistrationToken failedTokens[2] = {};
        wf::EventRegistrationToken unhandledToken = {};

        const std::wstring secondPageName = TypeNameText(SecondTestPage::typeid);
        const std::wstring thirdPageName = TypeNameText(ThirdTestPage::typeid);

        // UI thread only: the NavigationFailed handler's call count, last target type and failure code, and that it
        // was raised by the Frame.
        auto verifyFailedHandler = [&](int index, int count, const std::wstring& sourcePageType)
        {
            VERIFY_ARE_EQUAL(count, log->failedCount[index]);
            VERIFY_ARE_EQUAL(sourcePageType, log->failedSourcePageType[index]);
            VERIFY_ARE_EQUAL(static_cast<int>(E_NOTIMPL), log->failedHResult[index]);
            VERIFY_ARE_EQUAL(GetIdentity(frame), log->failedSender[index]);
        };

        // The NavigationFailed handlers set Handled except in the unhandled step; Application.UnhandledException only
        // keeps an unhandled navigation failure from failing the app. Whether it is delivered depends on the test host,
        // so its count is logged, not asserted.
        auto removeUnhandledHandler = wil::scope_exit([&unhandledToken]()
        {
            try
            {
                RunOnUIThread([&unhandledToken]()
                {
                    if (unhandledToken.Value != 0)
                    {
                        xaml::Application::Current->UnhandledException -= unhandledToken;
                    }
                });
            }
            catch (...) {}
        });

        RunOnUIThread([&]()
        {
            unhandledToken = xaml::Application::Current->UnhandledException += ref new xaml::UnhandledExceptionEventHandler(
                [log](Platform::Object^, xaml::UnhandledExceptionEventArgs^ args)
                {
                    ++log->unhandledCount;
                    args->Handled = true;
                });

            FirstTestPage::CacheMode = NavigationCacheMode::Disabled;
            SecondTestPage::CacheMode = NavigationCacheMode::Disabled;
            ThirdTestPage::CacheMode = NavigationCacheMode::Disabled;
            FirstTestPage::Counter = 1;
            SecondTestPage::Counter = 2;
            ThirdTestPage::Counter = 3;

            frame = ref new xaml_controls::Frame();
            frame->Navigated += ref new xaml_navigation::NavigatedEventHandler(
                [log, throwOnNavigated](Platform::Object^, xaml_navigation::NavigationEventArgs^)
                {
                    ++log->navigatedCount;
                    if (*throwOnNavigated)
                    {
                        throw ref new Platform::NotImplementedException();
                    }
                });
            for (int index = 0; index < 2; ++index)
            {
                failedTokens[index] = frame->NavigationFailed += ref new xaml_navigation::NavigationFailedEventHandler(
                    [log, index, handleFailure](Platform::Object^ sender, xaml_navigation::NavigationFailedEventArgs^ e)
                    {
                        ++log->failedCount[index];
                        log->failedSourcePageType[index] = TypeNameText(e->SourcePageType);
                        log->failedHResult[index] = e->Exception.Value;
                        log->failedSender[index] = GetIdentity(sender);
                        e->Handled = *handleFailure;
                    });
            }
            TestServices::WindowHelper->WindowContent = frame;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_SUCCEEDED(TryNavigate(frame, FirstTestPage::typeid, L"First"));
            firstPage = frame->Content;
            VERIFY_IS_NOT_NULL(dynamic_cast<FirstTestPage^>(firstPage));
            VERIFY_ARE_EQUAL(1, log->navigatedCount);
            VERIFY_ARE_EQUAL(0, log->failedCount[0]);
            VERIFY_ARE_EQUAL(0, log->failedCount[1]);
        });
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"Navigate to SecondTestPage while the Navigated handler fails.");
        RunOnUIThread([&]()
        {
            *throwOnNavigated = true;

            // Both handlers handle the failure, so Navigate does not throw.
            VERIFY_SUCCEEDED(TryNavigate(frame, SecondTestPage::typeid, L"Second"));
            VERIFY_ARE_EQUAL(2, log->navigatedCount);
            verifyFailedHandler(0, 1, secondPageName);
            verifyFailedHandler(1, 1, secondPageName);

            // The page that was already shown is the content again; the new page was not kept.
            VERIFY_IS_TRUE(IsSameObject(firstPage, frame->Content));
            VERIFY_IS_NULL(dynamic_cast<SecondTestPage^>(frame->Content));
            VERIFY_ARE_EQUAL(1, FirstPageInstanceCounter(frame->Content));
        });
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"Remove only the first NavigationFailed handler and fail again.");
        RunOnUIThread([&]()
        {
            frame->NavigationFailed -= failedTokens[0];

            VERIFY_SUCCEEDED(TryNavigate(frame, ThirdTestPage::typeid, L"Third"));
            VERIFY_ARE_EQUAL(3, log->navigatedCount);
            verifyFailedHandler(0, 1, secondPageName);
            verifyFailedHandler(1, 2, thirdPageName);
            VERIFY_IS_TRUE(IsSameObject(firstPage, frame->Content));
        });
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"Fail again while the remaining NavigationFailed handler leaves the failure unhandled.");
        RunOnUIThread([&]()
        {
            *handleFailure = false;

            // The unhandled failure is returned from Navigate, and the page that was already shown stays.
            const HRESULT navigateResult = TryNavigate(frame, SecondTestPage::typeid, L"Second unhandled");
            *handleFailure = true;
            VERIFY_FAILED(navigateResult);
            VERIFY_ARE_EQUAL(4, log->navigatedCount);
            verifyFailedHandler(0, 1, secondPageName);
            verifyFailedHandler(1, 3, secondPageName);
            VERIFY_IS_TRUE(IsSameObject(firstPage, frame->Content));
            VERIFY_IS_NULL(dynamic_cast<SecondTestPage^>(frame->Content));
        });
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"Remove the last NavigationFailed handler, stop failing and navigate.");
        RunOnUIThread([&]()
        {
            frame->NavigationFailed -= failedTokens[1];
            *throwOnNavigated = false;

            VERIFY_SUCCEEDED(TryNavigate(frame, ThirdTestPage::typeid, L"Third again"));
            VERIFY_ARE_EQUAL(5, log->navigatedCount);
            auto thirdPage = dynamic_cast<ThirdTestPage^>(frame->Content);
            VERIFY_IS_NOT_NULL(thirdPage);
            VERIFY_ARE_EQUAL(3, thirdPage->InstanceCounter);
            VERIFY_ARE_EQUAL(1, log->failedCount[0]);
            VERIFY_ARE_EQUAL(3, log->failedCount[1]);
            LOG_OUTPUT(L"Application.UnhandledException was raised %d time(s).", log->unhandledCount);
        });
    }

    void FrameCoverageIntegrationTests::NavigatingCancelRaisesNavigationStopped()
    {
        TestCleanupWrapper cleanup;
        auto resetPages = ResetTestPagesOnExit();
        auto pageLog = std::make_shared<PageCallLog>();
        auto clearPageLog = InstallPageCallLog(pageLog);

        struct FrameEventLog
        {
            int navigating = 0;
            int navigated = 0;
            int stopped = 0;
            NavigationMode stoppedMode = NavigationMode::Refresh;
            std::wstring stoppedSourcePageType;
            std::wstring stoppedParameter;
        };

        auto events = std::make_shared<FrameEventLog>();
        xaml_controls::Frame^ frame = nullptr;
        FrameCovRecordingPage^ currentPage = nullptr;
        const wxaml_interop::TypeName firstPageType = FirstTestPage::typeid;
        const std::wstring firstPageName = TypeNameText(firstPageType);

        RunOnUIThread([&]()
        {
            FirstTestPage::CacheMode = NavigationCacheMode::Disabled;
            FirstTestPage::Counter = 7;

            frame = ref new xaml_controls::Frame();
            frame->Navigating += ref new xaml_navigation::NavigatingCancelEventHandler(
                [events](Platform::Object^, xaml_navigation::NavigatingCancelEventArgs^) { ++events->navigating; });
            frame->Navigated += ref new xaml_navigation::NavigatedEventHandler(
                [events](Platform::Object^, xaml_navigation::NavigationEventArgs^) { ++events->navigated; });
            frame->NavigationStopped += ref new xaml_navigation::NavigationStoppedEventHandler(
                [events](Platform::Object^, xaml_navigation::NavigationEventArgs^ e)
                {
                    ++events->stopped;
                    events->stoppedMode = e->NavigationMode;
                    events->stoppedSourcePageType = TypeNameText(e->SourcePageType);
                    events->stoppedParameter = DescribeParameter(e->Parameter);
                });

            // The current page is shown directly (not navigated to) and cancels any navigation away from it.
            currentPage = ref new FrameCovRecordingPage();
            currentPage->SetCancelNavigatingFrom(true);
            frame->Content = currentPage;
            TestServices::WindowHelper->WindowContent = frame;
        });
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"Navigate while the current page cancels in OnNavigatingFrom.");
        RunOnUIThread([&]()
        {
            VERIFY_IS_NOT_NULL(currentPage);
            const int pageId = currentPage->GetId();
            VERIFY_SUCCEEDED(TryNavigate(frame, firstPageType, L"Target"));

            // Frame.Navigating was not canceled, so the page was asked and canceled.
            VERIFY_ARE_EQUAL(1, events->navigating);
            VERIFY_ARE_EQUAL(1, CountCalls(pageLog, pageId, PageCallKind::NavigatingFrom));
            const PageCall navigatingFrom = LastCall(pageLog, pageId, PageCallKind::NavigatingFrom);
            VERIFY_ARE_EQUAL(NavigationMode::New, navigatingFrom.mode);
            VERIFY_ARE_EQUAL(std::wstring(L"Target"), navigatingFrom.parameter);
            VERIFY_ARE_EQUAL(firstPageName, navigatingFrom.sourcePageTypeName);

            // The canceled navigation is reported once through NavigationStopped and does not complete.
            VERIFY_ARE_EQUAL(1, events->stopped);
            VERIFY_ARE_EQUAL(NavigationMode::New, events->stoppedMode);
            VERIFY_ARE_EQUAL(firstPageName, events->stoppedSourcePageType);
            VERIFY_ARE_EQUAL(std::wstring(L"Target"), events->stoppedParameter);
            VERIFY_ARE_EQUAL(0, events->navigated);
            VERIFY_IS_TRUE(IsSameObject(currentPage, frame->Content));
            VERIFY_ARE_EQUAL(0, CountCalls(pageLog, pageId, PageCallKind::NavigatedFrom));
            VERIFY_ARE_EQUAL(0, frame->BackStackDepth);
            VERIFY_IS_FALSE(frame->CanGoBack);
            VERIFY_ARE_EQUAL(0u, frame->ForwardStack->Size);
        });
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"Navigate again after the page stops canceling.");
        RunOnUIThread([&]()
        {
            VERIFY_IS_NOT_NULL(currentPage);
            const int pageId = currentPage->GetId();
            currentPage->SetCancelNavigatingFrom(false);
            VERIFY_SUCCEEDED(TryNavigate(frame, firstPageType, L"Target"));

            VERIFY_ARE_EQUAL(2, events->navigating);
            VERIFY_ARE_EQUAL(2, CountCalls(pageLog, pageId, PageCallKind::NavigatingFrom));
            VERIFY_ARE_EQUAL(1, events->stopped);
            VERIFY_ARE_EQUAL(1, events->navigated);

            auto newPage = dynamic_cast<FirstTestPage^>(frame->Content);
            VERIFY_IS_NOT_NULL(newPage);
            VERIFY_ARE_EQUAL(7, newPage->InstanceCounter);
            VERIFY_ARE_EQUAL(firstPageName, TypeNameText(frame->CurrentSourcePageType));

            VERIFY_ARE_EQUAL(1, CountCalls(pageLog, pageId, PageCallKind::NavigatedFrom));
            const PageCall navigatedFrom = LastCall(pageLog, pageId, PageCallKind::NavigatedFrom);
            VERIFY_ARE_EQUAL(NavigationMode::New, navigatedFrom.mode);
            VERIFY_ARE_EQUAL(std::wstring(L"Target"), navigatedFrom.parameter);
        });
    }

    void FrameCoverageIntegrationTests::DisablingCacheModeOfCachedPageEvictsIt()
    {
        TestCleanupWrapper cleanup;
        auto resetPages = ResetTestPagesOnExit();

        xaml_controls::Frame^ frame = nullptr;
        FirstTestPage^ firstPage = nullptr;
        FirstTestPage^ recreatedFirstPage = nullptr;
        ThirdTestPage^ thirdPage = nullptr;

        auto disableCaching = [](xaml_controls::Page^ page)
        {
            return TryCall(L"Setting NavigationCacheMode", [page]() { page->NavigationCacheMode = NavigationCacheMode::Disabled; });
        };

        RunOnUIThread([&]()
        {
            FirstTestPage::CacheMode = NavigationCacheMode::Enabled;
            SecondTestPage::CacheMode = NavigationCacheMode::Disabled;
            ThirdTestPage::CacheMode = NavigationCacheMode::Required;
            FirstTestPage::Counter = 1;
            SecondTestPage::Counter = 10;
            ThirdTestPage::Counter = 20;

            frame = ref new xaml_controls::Frame();
            TestServices::WindowHelper->WindowContent = frame;
        });
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"A page cached with NavigationCacheMode=Enabled is reused when going back.");
        RunOnUIThread([&]()
        {
            VERIFY_SUCCEEDED(TryNavigate(frame, FirstTestPage::typeid, L"First"));
            firstPage = dynamic_cast<FirstTestPage^>(frame->Content);
            VERIFY_IS_NOT_NULL(firstPage);
            VERIFY_ARE_EQUAL(1, firstPage->InstanceCounter);
            VERIFY_ARE_EQUAL(NavigationCacheMode::Enabled, firstPage->NavigationCacheMode);

            VERIFY_SUCCEEDED(TryNavigate(frame, SecondTestPage::typeid, L"S1"));
            FirstTestPage::Counter = 2;
            VERIFY_SUCCEEDED(TryGoBack(frame));
            VERIFY_IS_TRUE(IsSameObject(firstPage, frame->Content));
            VERIFY_ARE_EQUAL(1, FirstPageInstanceCounter(frame->Content));

            VERIFY_SUCCEEDED(TryNavigate(frame, SecondTestPage::typeid, L"S2"));
            VERIFY_IS_NOT_NULL(dynamic_cast<SecondTestPage^>(frame->Content));
            // The cached page still knows its Frame, so it can remove itself from that Frame's cache.
            VERIFY_IS_TRUE(IsSameObject(frame, firstPage->Frame));
        });
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"Disable caching on the cached page, then go back.");
        RunOnUIThread([&]()
        {
            VERIFY_IS_NOT_NULL(firstPage);
            VERIFY_SUCCEEDED(disableCaching(firstPage));
            VERIFY_ARE_EQUAL(NavigationCacheMode::Disabled, firstPage->NavigationCacheMode);
            VERIFY_IS_NOT_NULL(dynamic_cast<SecondTestPage^>(frame->Content));

            VERIFY_SUCCEEDED(TryGoBack(frame));
            recreatedFirstPage = dynamic_cast<FirstTestPage^>(frame->Content);
            VERIFY_IS_NOT_NULL(recreatedFirstPage);
            VERIFY_IS_FALSE(IsSameObject(firstPage, recreatedFirstPage));
            VERIFY_ARE_EQUAL(2, recreatedFirstPage->InstanceCounter);
            VERIFY_ARE_EQUAL(0, frame->BackStackDepth);
            VERIFY_ARE_EQUAL(1u, frame->ForwardStack->Size);
        });
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"The new instance (NavigationCacheMode Enabled) is cached again.");
        RunOnUIThread([&]()
        {
            VERIFY_SUCCEEDED(TryNavigate(frame, SecondTestPage::typeid, L"S3"));
            FirstTestPage::Counter = 3;
            VERIFY_SUCCEEDED(TryGoBack(frame));
            VERIFY_IS_TRUE(IsSameObject(recreatedFirstPage, frame->Content));
            VERIFY_ARE_EQUAL(2, FirstPageInstanceCounter(frame->Content));
        });
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"A page cached with NavigationCacheMode=Required is reused until its caching is disabled.");
        RunOnUIThread([&]()
        {
            VERIFY_SUCCEEDED(TryNavigate(frame, ThirdTestPage::typeid, L"Third"));
            thirdPage = dynamic_cast<ThirdTestPage^>(frame->Content);
            VERIFY_IS_NOT_NULL(thirdPage);
            VERIFY_ARE_EQUAL(20, thirdPage->InstanceCounter);

            VERIFY_SUCCEEDED(TryNavigate(frame, SecondTestPage::typeid, L"S4"));
            ThirdTestPage::Counter = 21;
            VERIFY_SUCCEEDED(TryGoBack(frame));
            VERIFY_IS_TRUE(IsSameObject(thirdPage, frame->Content));

            VERIFY_SUCCEEDED(TryNavigate(frame, SecondTestPage::typeid, L"S5"));
            VERIFY_IS_TRUE(IsSameObject(frame, thirdPage->Frame));
            VERIFY_SUCCEEDED(disableCaching(thirdPage));

            VERIFY_SUCCEEDED(TryGoBack(frame));
            auto recreatedThirdPage = dynamic_cast<ThirdTestPage^>(frame->Content);
            VERIFY_IS_NOT_NULL(recreatedThirdPage);
            VERIFY_IS_FALSE(IsSameObject(thirdPage, recreatedThirdPage));
            VERIFY_ARE_EQUAL(21, recreatedThirdPage->InstanceCounter);

            // Disabling the Required page did not evict the Enabled one.
            VERIFY_SUCCEEDED(TryGoBack(frame));
            VERIFY_IS_TRUE(IsSameObject(recreatedFirstPage, frame->Content));
        });
    }

    void FrameCoverageIntegrationTests::DependencyPropertyIdentifiersMatchTypedGetters()
    {
        TestCleanupWrapper cleanup;
        using xaml_controls::Frame;

        Frame^ frame = nullptr;

        // UI thread only: typed getters and GetValue through the identifiers agree on the navigation state.
        auto verifyNavigationProperties = [&](bool canGoBack, bool canGoForward, int backStackDepth)
        {
            VERIFY_ARE_EQUAL(canGoBack, frame->CanGoBack);
            VERIFY_ARE_EQUAL(canGoBack ? 1 : 0, GetBooleanValue(frame, Frame::CanGoBackProperty));
            VERIFY_ARE_EQUAL(canGoForward, frame->CanGoForward);
            VERIFY_ARE_EQUAL(canGoForward ? 1 : 0, GetBooleanValue(frame, Frame::CanGoForwardProperty));
            VERIFY_ARE_EQUAL(backStackDepth, frame->BackStackDepth);
            VERIFY_ARE_EQUAL(backStackDepth, GetInt32Value(frame, Frame::BackStackDepthProperty));
        };

        RunOnUIThread([&]()
        {
            frame = ref new Frame();
            TestServices::WindowHelper->WindowContent = frame;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto readIdentifiers = []()
            {
                return std::vector<uintptr_t> {
                    GetIdentity(Frame::CacheSizeProperty),
                    GetIdentity(Frame::CanGoBackProperty),
                    GetIdentity(Frame::CanGoForwardProperty),
                    GetIdentity(Frame::CurrentSourcePageTypeProperty),
                    GetIdentity(Frame::SourcePageTypeProperty),
                    GetIdentity(Frame::BackStackDepthProperty),
                    GetIdentity(Frame::BackStackProperty),
                    GetIdentity(Frame::ForwardStackProperty),
                    GetIdentity(Frame::IsNavigationStackEnabledProperty),
                };
            };

            // Every identifier exists, is distinct from the others, and is the same object on every read.
            const auto identifiers = readIdentifiers();
            const auto identifiersReadAgain = readIdentifiers();
            for (size_t i = 0; i < identifiers.size(); ++i)
            {
                VERIFY_ARE_NOT_EQUAL(static_cast<uintptr_t>(0), identifiers[i]);
                VERIFY_ARE_EQUAL(identifiers[i], identifiersReadAgain[i]);
                for (size_t j = i + 1; j < identifiers.size(); ++j)
                {
                    VERIFY_ARE_NOT_EQUAL(identifiers[i], identifiers[j]);
                }
            }

            // Documented defaults, through both the typed getters and the identifiers.
            VERIFY_ARE_EQUAL(10, frame->CacheSize);
            VERIFY_ARE_EQUAL(10, GetInt32Value(frame, Frame::CacheSizeProperty));
            VERIFY_IS_TRUE(frame->IsNavigationStackEnabled);
            VERIFY_ARE_EQUAL(1, GetBooleanValue(frame, Frame::IsNavigationStackEnabledProperty));
            verifyNavigationProperties(false, false, 0);

            // CacheSize written through the typed setter and through the identifier.
            frame->CacheSize = 3;
            VERIFY_ARE_EQUAL(3, frame->CacheSize);
            VERIFY_ARE_EQUAL(3, GetInt32Value(frame, Frame::CacheSizeProperty));
            frame->SetValue(Frame::CacheSizeProperty, 1);
            VERIFY_ARE_EQUAL(1, frame->CacheSize);
            VERIFY_ARE_EQUAL(1, GetInt32Value(frame, Frame::CacheSizeProperty));

            // IsNavigationStackEnabled written through the identifier, then restored with the typed setter.
            frame->SetValue(Frame::IsNavigationStackEnabledProperty, false);
            VERIFY_IS_FALSE(frame->IsNavigationStackEnabled);
            frame->IsNavigationStackEnabled = true;
            VERIFY_ARE_EQUAL(1, GetBooleanValue(frame, Frame::IsNavigationStackEnabledProperty));
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_SUCCEEDED(TryNavigate(frame, PageTypeName(), L"A"));
            VERIFY_SUCCEEDED(TryNavigate(frame, PageTypeName(), L"B"));
            verifyNavigationProperties(true, false, 1);
            // Navigation does not change CacheSize.
            VERIFY_ARE_EQUAL(1, frame->CacheSize);

            VERIFY_SUCCEEDED(TryGoBack(frame));
            verifyNavigationProperties(false, true, 0);
        });
    }

    void FrameCoverageIntegrationTests::VerifyPropertyCallbackFailureDuringCommitRestoresFrameState()
    {
        TestCleanupWrapper cleanup;
        // The callback's failure is reported to NavigationFailed; keep stack printing quiet.
        DisableErrorReportingScopeGuard disableErrors;
        auto resetPages = ResetTestPagesOnExit();

        struct CallbackLog
        {
            bool failNext = false;
            std::wstring values;
            int failedCount = 0;
            int failedHResult = 0;
            std::wstring failedType;
        };
        auto log = std::make_shared<CallbackLog>();

        struct Results
        {
            HRESULT callResult = S_OK;
            HRESULT failingNavigateResult = E_FAIL;
            bool firstPageKept = false;
            bool canGoBack = true;
            bool canGoForward = true;
            int backStackDepth = -1;
            std::wstring sourcePageType;
            std::wstring currentSourcePageType;
            std::wstring valuesAfterFailure;
            bool contentIsThird = false;
            int depthAfterThird = -1;
            std::wstring backEntryType;
        } results;

        xaml_controls::Frame^ frame = nullptr;
        long long callbackToken = 0;
        auto track = [&results](HRESULT hr) { if (SUCCEEDED(results.callResult)) { results.callResult = hr; } };

        RunOnUIThread([&]()
        {
            frame = ref new xaml_controls::Frame();
            frame->NavigationFailed += ref new xaml_navigation::NavigationFailedEventHandler(
                [log](Platform::Object^, xaml_navigation::NavigationFailedEventArgs^ e)
                {
                    ++log->failedCount;
                    log->failedHResult = e->Exception.Value;
                    log->failedType = TypeNameText(e->SourcePageType);
                    e->Handled = true;
                });
            // CurrentSourcePageType is the last property the Frame updates when it commits a navigation.
            callbackToken = frame->RegisterPropertyChangedCallback(xaml_controls::Frame::CurrentSourcePageTypeProperty,
                ref new xaml::DependencyPropertyChangedCallback([log](xaml::DependencyObject^ sender, xaml::DependencyProperty^)
                {
                    log->values += TypeNameText(safe_cast<xaml_controls::Frame^>(sender)->CurrentSourcePageType) + L";";
                    if (log->failNext)
                    {
                        log->failNext = false;
                        throw ref new Platform::NotImplementedException();
                    }
                }));
            TestServices::WindowHelper->WindowContent = frame;
        });
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"Navigate while the CurrentSourcePageType callback fails once.");
        RunOnUIThread([&]()
        {
            track(TryNavigate(frame, FirstTestPage::typeid, L"First"));
            const auto firstPage = frame->Content;
            log->failNext = true;
            results.failingNavigateResult = TryNavigate(frame, SecondTestPage::typeid, L"Second");
            results.firstPageKept = IsSameObject(firstPage, frame->Content);
            results.canGoBack = frame->CanGoBack;
            results.canGoForward = frame->CanGoForward;
            results.backStackDepth = frame->BackStackDepth;
            results.sourcePageType = TypeNameText(frame->SourcePageType);
            results.currentSourcePageType = TypeNameText(frame->CurrentSourcePageType);
            results.valuesAfterFailure = log->values;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            track(TryNavigate(frame, ThirdTestPage::typeid, L"Third"));
            results.contentIsThird = dynamic_cast<ThirdTestPage^>(frame->Content) != nullptr;
            results.depthAfterThird = frame->BackStackDepth;
            results.backEntryType = frame->BackStack->Size == 1u ? TypeNameText(frame->BackStack->GetAt(0)->SourcePageType) : std::wstring();
            frame->UnregisterPropertyChangedCallback(xaml_controls::Frame::CurrentSourcePageTypeProperty, callbackToken);
        });

        const std::wstring firstName = TypeNameText(FirstTestPage::typeid);
        const std::wstring secondName = TypeNameText(SecondTestPage::typeid);
        VERIFY_SUCCEEDED(results.callResult);

        // The handled failure is reported once for the target page, and Navigate does not throw.
        VERIFY_SUCCEEDED(results.failingNavigateResult);
        VERIFY_ARE_EQUAL(1, log->failedCount);
        VERIFY_ARE_EQUAL(static_cast<int>(E_NOTIMPL), log->failedHResult);
        VERIFY_ARE_EQUAL(secondName, log->failedType);

        // Everything the commit had already changed is restored: the page, the navigation properties and the history.
        VERIFY_IS_TRUE(results.firstPageKept);
        VERIFY_IS_FALSE(results.canGoBack);
        VERIFY_IS_FALSE(results.canGoForward);
        VERIFY_ARE_EQUAL(0, results.backStackDepth);
        VERIFY_ARE_EQUAL(firstName, results.sourcePageType);
        VERIFY_ARE_EQUAL(firstName, results.currentSourcePageType);
        VERIFY_ARE_EQUAL(firstName + L";" + secondName + L";" + firstName + L";", results.valuesAfterFailure);

        // The next navigation commits normally; the failed one left no history entry.
        VERIFY_IS_TRUE(results.contentIsThird);
        VERIFY_ARE_EQUAL(1, results.depthAfterThird);
        VERIFY_ARE_EQUAL(firstName, results.backEntryType);
    }

    void FrameCoverageIntegrationTests::VerifyReducingCacheSizeEvictsLeastRecentlyUsedPages()
    {
        TestCleanupWrapper cleanup;
        auto resetPages = ResetTestPagesOnExit();

        // Results copied out of the UI thread; navigation call failures keep the first failure code.
        struct Results
        {
            HRESULT callResult = S_OK;
            bool secondReusedOnBack = false;
            bool thirdReplacedAfterDisabling = false;
            int recreatedThirdCounter = -1;
            int cacheSize = -1;
            bool secondReusedAfterReduce = false;
            bool firstReplacedAfterReduce = false;
            int recreatedFirstCounter = -1;
            bool secondReusedAgain = false;
            bool thirdReplacedAfterReduce = false;
            int thirdCounterAfterReduce = -1;
        } results;

        xaml_controls::Frame^ frame = nullptr;
        auto track = [&results](HRESULT hr) { if (SUCCEEDED(results.callResult)) { results.callResult = hr; } };
        auto goForward = [](xaml_controls::Frame^ target) { return TryCall(L"GoForward", [target]() { target->GoForward(); }); };
        auto thirdCounter = [](Platform::Object^ content)
        {
            auto page = dynamic_cast<ThirdTestPage^>(content);
            return page == nullptr ? -1 : page->InstanceCounter;
        };

        RunOnUIThread([&]()
        {
            FirstTestPage::CacheMode = NavigationCacheMode::Enabled;
            SecondTestPage::CacheMode = NavigationCacheMode::Enabled;
            ThirdTestPage::CacheMode = NavigationCacheMode::Enabled;
            FirstTestPage::Counter = 1;
            SecondTestPage::Counter = 10;
            ThirdTestPage::Counter = 20;

            frame = ref new xaml_controls::Frame();
            TestServices::WindowHelper->WindowContent = frame;
        });
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"Cache three pages, go back to the middle one, then disable caching on the newest one.");
        RunOnUIThread([&]()
        {
            track(TryNavigate(frame, FirstTestPage::typeid, L"F"));
            const auto first = frame->Content;
            track(TryNavigate(frame, SecondTestPage::typeid, L"S"));
            const auto second = frame->Content;
            track(TryNavigate(frame, ThirdTestPage::typeid, L"T"));
            const auto third = dynamic_cast<ThirdTestPage^>(frame->Content);
            FirstTestPage::Counter = 2;
            SecondTestPage::Counter = 11;
            ThirdTestPage::Counter = 21;

            track(TryGoBack(frame));
            results.secondReusedOnBack = IsSameObject(second, frame->Content);

            if (third != nullptr)
            {
                track(TryCall(L"Setting NavigationCacheMode", [third]() { third->NavigationCacheMode = NavigationCacheMode::Disabled; }));
            }
            track(goForward(frame));
            results.thirdReplacedAfterDisabling = third != nullptr && !IsSameObject(third, frame->Content);
            results.recreatedThirdCounter = thirdCounter(frame->Content);
            const auto recreatedThird = frame->Content;
            ThirdTestPage::Counter = 22;

            LOG_OUTPUT(L"Reduce CacheSize to 2 while three pages are cached, then walk the history.");
            frame->CacheSize = 2;
            results.cacheSize = frame->CacheSize;

            track(TryGoBack(frame));
            results.secondReusedAfterReduce = IsSameObject(second, frame->Content);
            track(TryGoBack(frame));
            results.firstReplacedAfterReduce = first != nullptr && !IsSameObject(first, frame->Content);
            results.recreatedFirstCounter = FirstPageInstanceCounter(frame->Content);
            track(goForward(frame));
            results.secondReusedAgain = IsSameObject(second, frame->Content);
            track(goForward(frame));
            results.thirdReplacedAfterReduce = recreatedThird != nullptr && !IsSameObject(recreatedThird, frame->Content);
            results.thirdCounterAfterReduce = thirdCounter(frame->Content);
        });

        VERIFY_SUCCEEDED(results.callResult);
        // Going back to a cached page reuses it.
        VERIFY_IS_TRUE(results.secondReusedOnBack);
        // Disabling caching on the cached newest page evicts it: going forward creates a new instance.
        VERIFY_IS_TRUE(results.thirdReplacedAfterDisabling);
        VERIFY_ARE_EQUAL(21, results.recreatedThirdCounter);
        VERIFY_ARE_EQUAL(2, results.cacheSize);
        // Of First, Second and Third, the least recently used (First) is evicted; Second stays cached.
        VERIFY_IS_TRUE(results.secondReusedAfterReduce);
        VERIFY_IS_TRUE(results.firstReplacedAfterReduce);
        VERIFY_ARE_EQUAL(2, results.recreatedFirstCounter);
        // Caching the new First page in the full cache evicts the least recently used Third, not Second.
        VERIFY_IS_TRUE(results.secondReusedAgain);
        VERIFY_IS_TRUE(results.thirdReplacedAfterReduce);
        VERIFY_ARE_EQUAL(22, results.thirdCounterAfterReduce);
    }

    void FrameCoverageIntegrationTests::VerifyPageStackChangesDuringNavigationAreRejected()
    {
        TestCleanupWrapper cleanup;
        auto resetPages = ResetTestPagesOnExit();
        const int invalidOperation = static_cast<int>(HRESULT_FROM_WIN32(ERROR_INVALID_OPERATION));

        struct NavigatingLog
        {
            bool armed = false;
            int calls = 0;
            HRESULT appendResult = S_OK;
            HRESULT clearResult = S_OK;
            unsigned int backStackSize = 0;
        };
        auto navigatingLog = std::make_shared<NavigatingLog>();

        struct Results
        {
            HRESULT callResult = S_OK;
            bool contentIsThird = false;
            int backStackDepth = -1;
            std::wstring backEntryTypes;
            Platform::String^ freshState = nullptr;
            HRESULT ownedAppendResult = S_OK;
            unsigned int otherBackStackSize = 99;
            bool otherCanGoBack = true;
            int ownerDepthAfterRemove = -1;
            HRESULT releasedAppendResult = E_FAIL;
            bool otherCanGoBackAfterAppend = false;
            int otherDepthAfterAppend = -1;
            bool canGoForwardAfterBack = false;
            bool canGoForwardWithOneLeft = false;
            unsigned int forwardSizeWithOneLeft = 0;
            bool canGoForwardAfterRemove = true;
            bool canGoForwardAfterAppend = false;
            unsigned int forwardSizeAfterAppend = 0;
            bool contentIsFirst = false;
            std::wstring currentTypeAfterForward;
            int depthAfterForward = -1;
            bool canGoBackAfterRestore = true;
            bool canGoForwardAfterRestore = true;
            int depthAfterRestore = -1;
            Platform::String^ restoredState = nullptr;
        } results;

        auto track = [&results](HRESULT hr) { if (SUCCEEDED(results.callResult)) { results.callResult = hr; } };
        xaml_controls::Frame^ frame = nullptr;
        xaml_controls::Frame^ otherFrame = nullptr;

        RunOnUIThread([&]()
        {
            frame = ref new xaml_controls::Frame();
            frame->Navigating += ref new xaml_navigation::NavigatingCancelEventHandler(
                [navigatingLog](Platform::Object^ sender, xaml_navigation::NavigatingCancelEventArgs^)
                {
                    if (!navigatingLog->armed)
                    {
                        return;
                    }
                    auto navigatingFrame = safe_cast<xaml_controls::Frame^>(sender);
                    ++navigatingLog->calls;
                    navigatingLog->appendResult = TryCall(L"BackStack.Append while navigating", [navigatingFrame]()
                    {
                        navigatingFrame->BackStack->Append(ref new xaml_navigation::PageStackEntry(ThirdTestPage::typeid, L"Extra", nullptr));
                    });
                    navigatingLog->clearResult = TryCall(L"BackStack.Clear while navigating", [navigatingFrame]() { navigatingFrame->BackStack->Clear(); });
                    navigatingLog->backStackSize = navigatingFrame->BackStack->Size;
                });
            TestServices::WindowHelper->WindowContent = frame;
            otherFrame = ref new xaml_controls::Frame();
        });
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"Change the BackStack from a Navigating handler.");
        RunOnUIThread([&]()
        {
            track(TryNavigate(frame, FirstTestPage::typeid, L"1"));
            track(TryNavigate(frame, SecondTestPage::typeid, L"2"));
            navigatingLog->armed = true;
            track(TryNavigate(frame, ThirdTestPage::typeid, L"3"));
            navigatingLog->armed = false;

            results.contentIsThird = dynamic_cast<ThirdTestPage^>(frame->Content) != nullptr;
            results.backStackDepth = frame->BackStackDepth;
            for (unsigned int i = 0; i < frame->BackStack->Size; ++i)
            {
                results.backEntryTypes += TypeNameText(frame->BackStack->GetAt(i)->SourcePageType) + L";";
            }
        });
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"Add an entry owned by another Frame, before and after its owner removes it.");
        RunOnUIThread([&]()
        {
            // A Frame that never navigated has no current page and an empty history.
            track(TryCall(L"GetNavigationState", [&]() { results.freshState = otherFrame->GetNavigationState(); }));

            auto ownedEntry = frame->BackStack->GetAt(0);
            results.ownedAppendResult = TryCall(L"Appending an owned entry", [&]() { otherFrame->BackStack->Append(ownedEntry); });
            results.otherBackStackSize = otherFrame->BackStack->Size;
            results.otherCanGoBack = otherFrame->CanGoBack;

            track(TryCall(L"BackStack.RemoveAt", [&]() { frame->BackStack->RemoveAt(0); }));
            results.ownerDepthAfterRemove = frame->BackStackDepth;
            results.releasedAppendResult = TryCall(L"Appending a released entry", [&]() { otherFrame->BackStack->Append(ownedEntry); });
            results.otherCanGoBackAfterAppend = otherFrame->CanGoBack;
            results.otherDepthAfterAppend = otherFrame->BackStackDepth;
        });
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"Remove and append ForwardStack entries.");
        RunOnUIThread([&]()
        {
            track(TryGoBack(frame));
            results.canGoForwardAfterBack = frame->CanGoForward;
            track(TryCall(L"ForwardStack.Append", [&]()
            {
                frame->ForwardStack->Append(ref new xaml_navigation::PageStackEntry(SecondTestPage::typeid, L"Extra", nullptr));
            }));
            track(TryCall(L"ForwardStack.RemoveAt", [&]() { frame->ForwardStack->RemoveAt(0); }));
            results.canGoForwardWithOneLeft = frame->CanGoForward;
            results.forwardSizeWithOneLeft = frame->ForwardStack->Size;
            track(TryCall(L"ForwardStack.RemoveAt", [&]() { frame->ForwardStack->RemoveAt(0); }));
            results.canGoForwardAfterRemove = frame->CanGoForward;
            track(TryCall(L"ForwardStack.Append", [&]()
            {
                frame->ForwardStack->Append(ref new xaml_navigation::PageStackEntry(FirstTestPage::typeid, L"Appended", nullptr));
            }));
            results.canGoForwardAfterAppend = frame->CanGoForward;
            results.forwardSizeAfterAppend = frame->ForwardStack->Size;

            track(TryCall(L"GoForward", [&]() { frame->GoForward(); }));
            results.contentIsFirst = dynamic_cast<FirstTestPage^>(frame->Content) != nullptr;
            results.currentTypeAfterForward = TypeNameText(frame->CurrentSourcePageType);
            results.depthAfterForward = frame->BackStackDepth;
        });
        TestServices::WindowHelper->WaitForIdle();

        LOG_OUTPUT(L"Restore the state of the Frame that never navigated.");
        RunOnUIThread([&]()
        {
            if (results.freshState != nullptr)
            {
                track(TryCall(L"SetNavigationState", [&]() { frame->SetNavigationState(results.freshState); }));
            }
            results.canGoBackAfterRestore = frame->CanGoBack;
            results.canGoForwardAfterRestore = frame->CanGoForward;
            results.depthAfterRestore = frame->BackStackDepth;
            track(TryCall(L"GetNavigationState", [&]() { results.restoredState = frame->GetNavigationState(); }));
        });

        VERIFY_SUCCEEDED(results.callResult);

        // Inside Navigating, both changes fail and the stack is unchanged; the navigation still completes.
        VERIFY_ARE_EQUAL(1, navigatingLog->calls);
        VERIFY_ARE_EQUAL(invalidOperation, static_cast<int>(navigatingLog->appendResult));
        VERIFY_ARE_EQUAL(invalidOperation, static_cast<int>(navigatingLog->clearResult));
        VERIFY_ARE_EQUAL(1u, navigatingLog->backStackSize);
        VERIFY_IS_TRUE(results.contentIsThird);
        VERIFY_ARE_EQUAL(2, results.backStackDepth);
        VERIFY_ARE_EQUAL(TypeNameText(FirstTestPage::typeid) + L";" + TypeNameText(SecondTestPage::typeid) + L";", results.backEntryTypes);

        // An entry owned by another Frame is rejected until its owner removes it.
        VERIFY_ARE_EQUAL(invalidOperation, static_cast<int>(results.ownedAppendResult));
        VERIFY_ARE_EQUAL(0u, results.otherBackStackSize);
        VERIFY_IS_FALSE(results.otherCanGoBack);
        VERIFY_ARE_EQUAL(1, results.ownerDepthAfterRemove);
        VERIFY_SUCCEEDED(results.releasedAppendResult);
        VERIFY_IS_TRUE(results.otherCanGoBackAfterAppend);
        VERIFY_ARE_EQUAL(1, results.otherDepthAfterAppend);

        // ForwardStack changes update CanGoForward (still true while one entry is left), and an appended entry is navigable.
        VERIFY_IS_TRUE(results.canGoForwardAfterBack);
        VERIFY_ARE_EQUAL(1u, results.forwardSizeWithOneLeft);
        VERIFY_IS_TRUE(results.canGoForwardWithOneLeft);
        VERIFY_IS_FALSE(results.canGoForwardAfterRemove);
        VERIFY_IS_TRUE(results.canGoForwardAfterAppend);
        VERIFY_ARE_EQUAL(1u, results.forwardSizeAfterAppend);
        VERIFY_IS_TRUE(results.contentIsFirst);
        VERIFY_ARE_EQUAL(TypeNameText(FirstTestPage::typeid), results.currentTypeAfterForward);
        VERIFY_ARE_EQUAL(1, results.depthAfterForward);

        // The state of a Frame that never navigated clears the history, and the Frame then reports that state again.
        VERIFY_IS_NOT_NULL(results.freshState);
        VERIFY_IS_FALSE(results.canGoBackAfterRestore);
        VERIFY_IS_FALSE(results.canGoForwardAfterRestore);
        VERIFY_ARE_EQUAL(0, results.depthAfterRestore);
        VERIFY_ARE_EQUAL(results.freshState, results.restoredState);
    }

    void FrameCoverageIntegrationTests::VerifySetNavigationStateAcceptsLegacyEntryWithoutTransitionFields()
    {
        TestCleanupWrapper cleanup;
        auto pageLog = std::make_shared<PageCallLog>();
        auto clearPageLog = InstallPageCallLog(pageLog);

        // Version 1, one entry, the current one at index 0: the page type and a string parameter, without the
        // transition-info fields that later versions write after the parameter. A field is "<length>,<text>".
        const std::wstring pageName = c_recordingPageFullName;
        const std::wstring parameter = L"Legacy";
        const std::wstring legacyState = L"1,1,0," + std::to_wstring(pageName.size()) + L"," + pageName + L","
            + std::to_wstring(static_cast<int>(wf::PropertyType::String)) + L"," + std::to_wstring(parameter.size()) + L"," + parameter;
        LOG_OUTPUT(L"Legacy state: %s", legacyState.c_str());

        HRESULT setResult = E_FAIL;
        int pageId = -1;
        int backStackDepth = -1;
        bool canGoBack = true;
        bool canGoForward = true;
        std::wstring currentSourcePageType;
        xaml_controls::Frame^ frame = nullptr;

        RunOnUIThread([&]()
        {
            frame = ref new xaml_controls::Frame();
            TestServices::WindowHelper->WindowContent = frame;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            setResult = TryCall(L"SetNavigationState", [&]() { frame->SetNavigationState(ref new Platform::String(legacyState.c_str())); });
            auto page = dynamic_cast<FrameCovRecordingPage^>(frame->Content);
            pageId = page == nullptr ? -1 : page->GetId();
            backStackDepth = frame->BackStackDepth;
            canGoBack = frame->CanGoBack;
            canGoForward = frame->CanGoForward;
            currentSourcePageType = TypeNameText(frame->CurrentSourcePageType);
        });

        // The entry's page is created and told it was navigated to (Back) with the entry's parameter.
        VERIFY_SUCCEEDED(setResult);
        VERIFY_ARE_NOT_EQUAL(-1, pageId);
        VERIFY_ARE_EQUAL(1, CountCalls(pageLog, pageId, PageCallKind::NavigatedTo));
        const PageCall navigatedTo = LastCall(pageLog, pageId, PageCallKind::NavigatedTo);
        VERIFY_ARE_EQUAL(NavigationMode::Back, navigatedTo.mode);
        VERIFY_ARE_EQUAL(parameter, navigatedTo.parameter);
        VERIFY_ARE_EQUAL(pageName, navigatedTo.sourcePageTypeName);
        VERIFY_ARE_EQUAL(pageName, currentSourcePageType);
        VERIFY_ARE_EQUAL(0, backStackDepth);
        VERIFY_IS_FALSE(canGoBack);
        VERIFY_IS_FALSE(canGoForward);
    }

    void FrameCoverageIntegrationTests::VerifySetNavigationStateRestoresTransitions()
    {
        TestCleanupWrapper cleanup;
        // The types that are no transition fail with an originated error; keep stack printing quiet.
        DisableErrorReportingScopeGuard disableErrors;

        xaml_controls::Frame^ frame = nullptr;

        // Restores two entries. The first one names a transition and its own state, which is "<length>,<text>" or "0".
        auto restoreWithTransition = [&frame](const wchar_t* type, const wchar_t* ownState)
        {
            const std::wstring state = L"1,2,1,31,Microsoft.UI.Xaml.Controls.Page,12,3,one," + std::to_wstring(wcslen(type)) + L"," + type + L"," + ownState
                + L",31,Microsoft.UI.Xaml.Controls.Page,12,3,two,0";
            LOG_OUTPUT(L"State: %s", state.c_str());
            return TryCall(L"SetNavigationState", [&]() { frame->SetNavigationState(ref new Platform::String(state.c_str()), true); });
        };

        RunOnUIThread([&]()
        {
            frame = ref new xaml_controls::Frame();
            TestServices::WindowHelper->WindowContent = frame;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            const wchar_t* const transitions[] =
            {
                L"Microsoft.UI.Xaml.Media.Animation.EntranceNavigationTransitionInfo",
                L"Microsoft.UI.Xaml.Media.Animation.DrillInNavigationTransitionInfo",
                L"Microsoft.UI.Xaml.Media.Animation.SlideNavigationTransitionInfo",
                L"Microsoft.UI.Xaml.Media.Animation.SuppressNavigationTransitionInfo",
                L"Microsoft.UI.Xaml.Media.Animation.ContinuumNavigationTransitionInfo",
                L"Microsoft.UI.Xaml.Media.Animation.CommonNavigationTransitionInfo",
            };

            for (auto transition : transitions)
            {
                for (auto ownState : { L"0", L"1,1" })
                {
                    VERIFY_SUCCEEDED(restoreWithTransition(transition, ownState));
                    VERIFY_ARE_EQUAL(2u, frame->BackStack->Size);
                    auto transitionInfo = frame->BackStack->GetAt(0)->NavigationTransitionInfo;
                    VERIFY_IS_NOT_NULL(transitionInfo);
                    VERIFY_ARE_EQUAL(ref new Platform::String(transition), transitionInfo->GetType()->FullName);
                    VERIFY_IS_NULL(frame->BackStack->GetAt(1)->NavigationTransitionInfo);
                }
            }

            // The last one, with the own state "1", is a CommonNavigationTransitionInfo that keeps one of its properties there.
            auto common = dynamic_cast<xaml_animation::CommonNavigationTransitionInfo^>(frame->BackStack->GetAt(0)->NavigationTransitionInfo);
            VERIFY_IS_NOT_NULL(common);
            VERIFY_IS_TRUE(common->IsStaggeringEnabled);

            for (auto other : { L"Microsoft.UI.Xaml.Controls.Button", L"Microsoft.UI.Xaml.Controls.Page", L"Microsoft.UI.Xaml.Media.Animation.EasingFunctionBase", L"Nowhere.NoTransitionInfo" })
            {
                VERIFY_FAILED(restoreWithTransition(other, L"0"));
            }

            VERIFY_SUCCEEDED(restoreWithTransition(transitions[0], L"0"));
            VERIFY_ARE_EQUAL(2u, frame->BackStack->Size);
        });
    }

    void FrameCoverageIntegrationTests::VerifyNavigationStateKeepsTransitions()
    {
        TestCleanupWrapper cleanup;
        xaml_controls::Frame^ frame = nullptr;
        FrameCovTransitionInfo^ own = nullptr;

        auto navigate = [&frame](const wchar_t* parameter, xaml_animation::NavigationTransitionInfo^ transitionInfo)
        {
            VERIFY_SUCCEEDED(TryCall(L"Navigate", [&]() { frame->Navigate(PageTypeName(), ref new Platform::String(parameter), transitionInfo); }));
        };
        auto getState = [](xaml_controls::Frame^ target)
        {
            Platform::String^ state = nullptr;
            VERIFY_SUCCEEDED(TryCall(L"GetNavigationState", [&]() { state = target->GetNavigationState(); }));
            LOG_OUTPUT(L"State: %s", state->Data());
            return state;
        };

        RunOnUIThread([&]()
        {
            frame = ref new xaml_controls::Frame();
            TestServices::WindowHelper->WindowContent = frame;
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            navigate(L"one", nullptr);
            navigate(L"two", nullptr);
            // Without a transition, the state is one that every version of WinUI can read.
            VERIFY_ARE_EQUAL(Platform::StringReference(L"1,2,1,31,Microsoft.UI.Xaml.Controls.Page,12,3,one,0,31,Microsoft.UI.Xaml.Controls.Page,12,3,two,0"), getState(frame));

            auto common = ref new xaml_animation::CommonNavigationTransitionInfo();
            common->IsStaggeringEnabled = true;
            own = ref new FrameCovTransitionInfo();
            own->Text = L"slowly, to the left";
            navigate(L"three", ref new xaml_animation::DrillInNavigationTransitionInfo());
            navigate(L"four", common);
            navigate(L"five", own);
            navigate(L"six", ref new FrameCovUnknownTransitionInfo());
            navigate(L"seven", ref new xaml_animation::SlideNavigationTransitionInfo());
            VERIFY_SUCCEEDED(TryGoBack(frame));
        });
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            auto state = getState(frame);
            // Version 2, which older versions of WinUI refuse. Seven entries, and the sixth is the current one.
            VERIFY_IS_TRUE(std::wstring(state->Data()).rfind(L"2,7,5,", 0) == 0);

            auto restoredFrame = ref new xaml_controls::Frame();
            VERIFY_SUCCEEDED(TryCall(L"SetNavigationState", [&]() { restoredFrame->SetNavigationState(state, true); }));
            VERIFY_ARE_EQUAL(6u, restoredFrame->BackStack->Size);
            VERIFY_ARE_EQUAL(1u, restoredFrame->ForwardStack->Size);
            auto transitionInfoAt = [restoredFrame](unsigned int index) { return restoredFrame->BackStack->GetAt(index)->NavigationTransitionInfo; };

            VERIFY_IS_NULL(transitionInfoAt(0));
            VERIFY_IS_NULL(transitionInfoAt(1));
            VERIFY_IS_NOT_NULL(dynamic_cast<xaml_animation::DrillInNavigationTransitionInfo^>(transitionInfoAt(2)));
            auto restoredCommon = dynamic_cast<xaml_animation::CommonNavigationTransitionInfo^>(transitionInfoAt(3));
            VERIFY_IS_NOT_NULL(restoredCommon);
            VERIFY_IS_TRUE(restoredCommon->IsStaggeringEnabled);
            auto restoredOwn = dynamic_cast<FrameCovTransitionInfo^>(transitionInfoAt(4));
            VERIFY_IS_NOT_NULL(restoredOwn);
            VERIFY_ARE_EQUAL(own->Text, restoredOwn->Text);
            // Nobody can create this one by its name, so it isn't in the state.
            VERIFY_IS_NULL(transitionInfoAt(5));
            VERIFY_IS_NOT_NULL(dynamic_cast<xaml_animation::SlideNavigationTransitionInfo^>(restoredFrame->ForwardStack->GetAt(0)->NavigationTransitionInfo));

            VERIFY_ARE_EQUAL(state, getState(restoredFrame));
        });
    }

} } } } } }
