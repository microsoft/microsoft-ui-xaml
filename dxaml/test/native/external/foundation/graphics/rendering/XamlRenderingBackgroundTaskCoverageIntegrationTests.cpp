// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "XamlRenderingBackgroundTaskCoverageIntegrationTests.h"
#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <DisableErrorReportingScopeGuard.h>

using namespace Microsoft::UI::Xaml::Media::Imaging;
using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace ::Windows::ApplicationModel::Background;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Foundation { namespace Graphics {

ref class RecordingRenderingTask sealed : public XamlRenderingBackgroundTask
{
public:
    property bool OnRunCalled { bool get() { return m_onRunCalled; } }

protected:
    virtual void OnRun(IBackgroundTaskInstance^ taskInstance) override
    {
        m_onRunCalled = true;
    }

private:
    bool m_onRunCalled = false;
};

ref class BackgroundTaskInstanceDouble sealed : public IBackgroundTaskInstance
{
public:
    virtual property Platform::Guid InstanceId { Platform::Guid get() { return Platform::Guid(); } }
    virtual property BackgroundTaskRegistration^ Task { BackgroundTaskRegistration^ get() { return nullptr; } }
    virtual property unsigned int Progress { unsigned int get() { return m_progress; } void set(unsigned int value) { m_progress = value; } }
    virtual property Platform::Object^ TriggerDetails { Platform::Object^ get() { return nullptr; } }
    virtual property unsigned int SuccessfulRunCount { unsigned int get() { return 0; } }
    virtual property unsigned int SuspendedCount { unsigned int get() { return 0; } }
    virtual event BackgroundTaskCanceledEventHandler^ Canceled;

    virtual BackgroundTaskDeferral^ GetDeferral()
    {
        ++m_deferralRequests;
        return nullptr;
    }

    property int DeferralRequests { int get() { return m_deferralRequests; } }

private:
    unsigned int m_progress = 0;
    int m_deferralRequests = 0;
};

bool XamlRenderingBackgroundTaskCoverageIntegrationTests::ClassSetup()
{
    CommonTestSetupHelper::CommonTestClassSetup();
    return true;
}

bool XamlRenderingBackgroundTaskCoverageIntegrationTests::TestSetup()
{
    TestServices::WindowHelper->InitializeXaml();
    return true;
}

bool XamlRenderingBackgroundTaskCoverageIntegrationTests::TestCleanup()
{
    TestServices::WindowHelper->ShutdownXaml();
    TestServices::WindowHelper->VerifyTestCleanup();
    return true;
}

void XamlRenderingBackgroundTaskCoverageIntegrationTests::VerifyStandaloneHostingAndRunIsUnavailable()
{
    TestCleanupWrapper cleanup;
    DisableErrorReportingScopeGuard disableErrorReporting;

    RecordingRenderingTask^ task = nullptr;
    BackgroundTaskInstanceDouble^ instance = nullptr;
    HRESULT enableHr = E_FAIL;
    HRESULT runHr = S_OK;

    RunOnUIThread([&]()
    {
        Platform::Object^ factory = nullptr;
        VERIFY_SUCCEEDED(::Windows::Foundation::GetActivationFactory(
            wrl::Wrappers::HStringReference(L"Microsoft.UI.Xaml.Media.Imaging.XamlRenderingBackgroundTask").Get(),
            reinterpret_cast<IInspectable**>(&factory)));
        auto statics = dynamic_cast<IXamlRenderingBackgroundTaskStaticsPrivate^>(factory);
        VERIFY_IS_NOT_NULL(statics);
        if (!statics)
        {
            return;
        }

        try
        {
            statics->EnableStandaloneHosting();
            statics->EnableStandaloneHosting(); // idempotent
            enableHr = S_OK;
        }
        catch (Platform::Exception^ e)
        {
            enableHr = e->HResult;
        }

        task = ref new RecordingRenderingTask();
        instance = ref new BackgroundTaskInstanceDouble();
        auto backgroundTask = dynamic_cast<IBackgroundTask^>(task);
        VERIFY_IS_NOT_NULL(backgroundTask);
        if (!backgroundTask)
        {
            return;
        }

        try
        {
            backgroundTask->Run(instance);
        }
        catch (Platform::Exception^ e)
        {
            runHr = e->HResult;
        }
    });
    TestServices::WindowHelper->WaitForIdle();

    VERIFY_ARE_EQUAL(S_OK, enableHr);
    VERIFY_ARE_EQUAL(E_UNEXPECTED, runHr, L"XamlRenderingBackgroundTask.Run is not available in WinUI 3.");

    RunOnUIThread([&]()
    {
        VERIFY_IS_NOT_NULL(task);
        VERIFY_IS_NOT_NULL(instance);
        if (task && instance)
        {
            VERIFY_IS_FALSE(task->OnRunCalled, L"OnRun must not be dispatched.");
            VERIFY_ARE_EQUAL(0, instance->DeferralRequests, L"Run fails before taking a deferral.");
        }
        task = nullptr;
        instance = nullptr;
    });
}

}}}}}}
