// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <RuntimeEnabledFeatureOverride.h>
#include <utility>
#include <vector>
#include "ConnectionIdOnPrimitiveIntegrationTests.h"

using namespace Platform;
using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Controls;
using namespace Microsoft::UI::Xaml::Markup;
using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Tests { namespace Native { namespace External { namespace Framework { namespace ComponentConnector {

    // A component root that records every IComponentConnector.Connect call made while markup is loaded into it.
    ref class ConnectionRecordingPage sealed
        : public Microsoft::UI::Xaml::Controls::Page
        , public Microsoft::UI::Xaml::Markup::IComponentConnector
    {
    public:
        virtual void Connect(int connectionId, Platform::Object^ target)
        {
            m_connections.emplace_back(connectionId, target);
        }

        virtual Microsoft::UI::Xaml::Markup::IComponentConnector^ GetBindingConnector(int, Platform::Object^)
        {
            return nullptr;
        }

    internal:
        const std::vector<std::pair<int, Platform::Object^>>& GetConnections()
        {
            return m_connections;
        }

        void ClearConnections()
        {
            m_connections.clear();
        }

    private:
        std::vector<std::pair<int, Platform::Object^>> m_connections;
    };

} } } } }

using namespace ::Tests::Native::External::Framework::ComponentConnector;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Framework {

        namespace
        {
            bool AreSameObject(Object^ first, Object^ second)
            {
                if (first == nullptr || second == nullptr)
                {
                    return (first == nullptr) && (second == nullptr);
                }

                Microsoft::WRL::ComPtr<IUnknown> firstIdentity;
                Microsoft::WRL::ComPtr<IUnknown> secondIdentity;
                VERIFY_SUCCEEDED(reinterpret_cast<IInspectable*>(first)->QueryInterface(IID_PPV_ARGS(&firstIdentity)));
                VERIFY_SUCCEEDED(reinterpret_cast<IInspectable*>(second)->QueryInterface(IID_PPV_ARGS(&secondIdentity)));
                return firstIdentity.Get() == secondIdentity.Get();
            }
        }

        bool ConnectionIdOnPrimitiveIntegrationTests::ClassSetup()
        {
            CommonTestSetupHelper::CommonTestClassSetup();
            return true;
        }

        bool ConnectionIdOnPrimitiveIntegrationTests::TestSetup()
        {
            TestServices::WindowHelper->InitializeXaml();
            return true;
        }

        bool ConnectionIdOnPrimitiveIntegrationTests::TestCleanup()
        {
            TestServices::WindowHelper->ShutdownXaml();
            TestServices::WindowHelper->VerifyTestCleanup();
            return true;
        }

        void ConnectionIdOnPrimitiveIntegrationTests::VerifyConnectionIdOnStringResource()
        {
            TestCleanupWrapper cleanup;

            // The product default (text written directly by the ObjectWriter) and the XBFv2 route used by the test
            // infrastructure both deliver connections; each load uses a fresh page.
            for (bool enforceXbfV2Stream : { false, true })
            {
                RuntimeEnabledFeatureOverride featureEnforceXbfV2Stream(RuntimeFeatureBehavior::RuntimeEnabledFeature::EnforceXbfV2Stream, enforceXbfV2Stream);
                LOG_OUTPUT(L"Parser route: EnforceXbfV2Stream=%s", enforceXbfV2Stream ? L"true" : L"false");

                RunOnUIThread([&]()
                {
                    auto page = ref new ConnectionRecordingPage();
                    bool loaded = false;
                    try
                    {
                        Application::LoadComponent(
                            page,
                            ref new ::Windows::Foundation::Uri(L"ms-appx:///resources/native/framework/componentconnector/PageWithStringConnectionId.xaml"),
                            Primitives::ComponentResourceLocation::Application);
                        loaded = true;
                    }
                    catch (Exception^ e)
                    {
                        LOG_OUTPUT(L"LoadComponent failed with 0x%08X: %s", static_cast<unsigned int>(e->HResult), e->Message ? e->Message->Data() : L"");
                    }
                    VERIFY_IS_TRUE(loaded, L"The component must load.");

                    // The connected string is still assigned to the property it was declared in.
                    VERIFY_ARE_EQUAL(StringReference(L"hello"), dynamic_cast<String^>(page->Tag));

                    auto grid = dynamic_cast<Grid^>(page->Content);
                    VERIFY_IS_NOT_NULL(grid);

                    unsigned int stringConnections = 0;
                    unsigned int gridConnections = 0;
                    for (const auto& connection : page->GetConnections())
                    {
                        LOG_OUTPUT(L"  Connect(%d)", connection.first);
                        if (connection.first == 9)
                        {
                            ++stringConnections;
                            auto value = dynamic_cast<String^>(connection.second);
                            VERIFY_IS_NOT_NULL(value, L"The x:String connection target must be the string value.");
                            if (value != nullptr)
                            {
                                VERIFY_ARE_EQUAL(StringReference(L"hello"), value);
                            }
                        }
                        else if (connection.first == 1)
                        {
                            ++gridConnections;
                            VERIFY_IS_TRUE(AreSameObject(grid, connection.second), L"The element connection target must be the loaded Grid.");
                        }
                        else
                        {
                            VERIFY_FAIL(L"Connect was called with a connection id that is not in the markup.");
                        }
                    }

                    VERIFY_ARE_EQUAL(1u, stringConnections, L"The x:String must be connected exactly once.");
                    VERIFY_ARE_EQUAL(1u, gridConnections, L"The Grid must be connected exactly once.");

                    page->ClearConnections();
                });
            }
        }
    }
} } } }
