// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include <MUX-ETWEvents.h>

#include "XamlPredicateWrapperDiagnosticsIntegrationTests.h"
#include <XamlTailored.h>
#include <DisableErrorReportingScopeGuard.h>
#include <PublicApiCallStartStopObserver.h>
#include "TraceConsumerSession.h"
#include <collection.h>
#include <functional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace Microsoft::UI::Xaml::Tests::Common::HostingCoverage;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Tools {
    namespace XamlDiagnostics {

        namespace
        {
            // Mirrors the internal Microsoft.UI.Xaml.Markup.IXamlPredicate interface (XamlOM; Evaluate takes an
            // IVectorView<HSTRING> of arguments and returns a Boolean) that the built-in predicate classes implement. It is
            // not in any public header or projection, and the predicate wrapper classes are not activatable, so the
            // wrappers can only be reached through XAML Diagnostics and a raw vtable. Every use first queries the object for
            // this IID and VERIFYs the result, so a change of the interface fails the test at that query instead of calling
            // through a wrong vtable.
            struct __declspec(uuid("9d571fda-ed2c-42c7-9f0f-e201180fbb96")) __declspec(novtable) IXamlPredicateAbi : public IInspectable
            {
                virtual HRESULT STDMETHODCALLTYPE Evaluate(IInspectable* arguments, BOOLEAN* returnValue) = 0;
            };

            constexpr wchar_t c_isTypePresent[] = L"Microsoft.UI.Xaml.Markup.IsTypePresent";
            constexpr wchar_t c_isTypeNotPresent[] = L"Microsoft.UI.Xaml.Markup.IsTypeNotPresent";

            // A type that exists on every supported Windows build, and one that exists on none.
            constexpr wchar_t c_presentType[] = L"Windows.Foundation.Uri";
            constexpr wchar_t c_absentType[] = L"Windows.Foundation.NoSuchTypeForXamlPredicateTests";

            ::Windows::Foundation::Collections::IVectorView<Platform::String^>^ MakeArguments(const std::vector<std::wstring>& items)
            {
                auto vector = ref new Platform::Collections::Vector<Platform::String^>();
                for (const auto& item : items)
                {
                    vector->Append(ref new Platform::String(item.c_str()));
                }
                return vector->GetView();
            }

            // The two predicate objects of a test. The objects belong to the UI thread, so they are released there.
            struct PredicatePair
            {
                wrl::ComPtr<IInspectable> presentInspectable;
                wrl::ComPtr<IInspectable> notPresentInspectable;
                wrl::ComPtr<IXamlPredicateAbi> isTypePresent;
                wrl::ComPtr<IXamlPredicateAbi> isTypeNotPresent;

                PredicatePair() = default;
                PredicatePair(const PredicatePair&) = delete;
                PredicatePair& operator=(const PredicatePair&) = delete;

                ~PredicatePair()
                {
                    try
                    {
                        RunOnUIThread([&]()
                        {
                            isTypePresent.Reset();
                            isTypeNotPresent.Reset();
                            presentInspectable.Reset();
                            notPresentInspectable.Reset();
                        });
                    }
                    catch (...)
                    {
                    }
                }
            };

            // Binds the objects behind the two temporary instances to their IXamlPredicate interface.
            void BindPredicates(const wrl::ComPtr<IXamlDiagnosticsTap>& tap, const TemporaryInstance& presentTemporary, const TemporaryInstance& notPresentTemporary, PredicatePair& predicates)
            {
                VERIFY_SUCCEEDED(tap->GetIInspectableFromHandle(presentTemporary.Handle, &predicates.presentInspectable));
                VERIFY_SUCCEEDED(tap->GetIInspectableFromHandle(notPresentTemporary.Handle, &predicates.notPresentInspectable));
                VERIFY_SUCCEEDED(predicates.presentInspectable.As(&predicates.isTypePresent));
                VERIFY_SUCCEEDED(predicates.notPresentInspectable.As(&predicates.isTypeNotPresent));
                // The two predicates are distinct runtime objects.
                VERIFY_ARE_NOT_EQUAL(presentTemporary.Handle, notPresentTemporary.Handle);
            }

            // Evaluates the predicate on the UI thread with the given arguments, since the predicate objects belong to it.
            struct Evaluation
            {
                HRESULT hr = E_PENDING;
                BOOLEAN result = FALSE;
            };

            Evaluation EvaluateOnUIThread(IXamlPredicateAbi* predicate, const std::vector<std::wstring>& items, BOOLEAN initialResult = FALSE)
            {
                Evaluation evaluation;
                evaluation.result = initialResult;
                RunOnUIThread([&]()
                {
                    auto arguments = MakeArguments(items);
                    evaluation.hr = predicate->Evaluate(reinterpret_cast<IInspectable*>(arguments), &evaluation.result);
                });
                return evaluation;
            }
        }

        bool XamlPredicateWrapperDiagnosticsIntegrationTests::ClassSetup()
        {
            CommonTestSetupHelper::CommonTestClassSetup();
            return true;
        }

        bool XamlPredicateWrapperDiagnosticsIntegrationTests::ClassCleanup()
        {
            return true;
        }

        bool XamlPredicateWrapperDiagnosticsIntegrationTests::TestSetup()
        {
            TestServices::WindowHelper->InitializeXaml();
            return EnsureTapLoaded();
        }

        bool XamlPredicateWrapperDiagnosticsIntegrationTests::TestCleanup()
        {
            TestServices::WindowHelper->ShutdownXaml();
            TestServices::WindowHelper->VerifyTestCleanup();
            return true;
        }

        void XamlPredicateWrapperDiagnosticsIntegrationTests::TypePredicatesReportWhetherAPlatformTypeIsPresent()
        {
            TestCleanupWrapper cleanup;

            // The predicates answer through the platform's type catalog; compare with it directly.
            bool presentTypeIsKnown = false;
            RunOnUIThread([&]()
            {
                presentTypeIsKnown = ::Windows::Foundation::Metadata::ApiInformation::IsTypePresent(ref new Platform::String(c_presentType));
            });
            VERIFY_IS_TRUE(presentTypeIsKnown, L"The platform type catalog knows the reference type on every supported Windows build.");

            const auto presentTemporary = CreateTemporaryInstance(c_isTypePresent);
            const auto notPresentTemporary = CreateTemporaryInstance(c_isTypeNotPresent);
            PredicatePair predicates;
            BindPredicates(m_tap, presentTemporary, notPresentTemporary, predicates);

            LOG_OUTPUT(L"A present type: IsTypePresent is true, IsTypeNotPresent is false.");
            auto presentEvaluation = EvaluateOnUIThread(predicates.isTypePresent.Get(), { c_presentType });
            VERIFY_ARE_EQUAL(S_OK, presentEvaluation.hr);
            VERIFY_IS_TRUE(!!presentEvaluation.result);
            auto notPresentEvaluation = EvaluateOnUIThread(predicates.isTypeNotPresent.Get(), { c_presentType }, TRUE);
            VERIFY_ARE_EQUAL(S_OK, notPresentEvaluation.hr);
            VERIFY_IS_FALSE(!!notPresentEvaluation.result);

            LOG_OUTPUT(L"An unknown type: IsTypePresent is false, IsTypeNotPresent is true.");
            presentEvaluation = EvaluateOnUIThread(predicates.isTypePresent.Get(), { c_absentType }, TRUE);
            VERIFY_ARE_EQUAL(S_OK, presentEvaluation.hr);
            VERIFY_IS_FALSE(!!presentEvaluation.result);
            notPresentEvaluation = EvaluateOnUIThread(predicates.isTypeNotPresent.Get(), { c_absentType });
            VERIFY_ARE_EQUAL(S_OK, notPresentEvaluation.hr);
            VERIFY_IS_TRUE(!!notPresentEvaluation.result);

            LOG_OUTPUT(L"An empty type name is not a present type.");
            presentEvaluation = EvaluateOnUIThread(predicates.isTypePresent.Get(), { L"" }, TRUE);
            VERIFY_ARE_EQUAL(S_OK, presentEvaluation.hr);
            VERIFY_IS_FALSE(!!presentEvaluation.result);
            notPresentEvaluation = EvaluateOnUIThread(predicates.isTypeNotPresent.Get(), { L"" });
            VERIFY_ARE_EQUAL(S_OK, notPresentEvaluation.hr);
            VERIFY_IS_TRUE(!!notPresentEvaluation.result);

            LOG_OUTPUT(L"Evaluating the present type again returns the same answer.");
            presentEvaluation = EvaluateOnUIThread(predicates.isTypePresent.Get(), { c_presentType });
            VERIFY_ARE_EQUAL(S_OK, presentEvaluation.hr);
            VERIFY_IS_TRUE(!!presentEvaluation.result);
        }

        void XamlPredicateWrapperDiagnosticsIntegrationTests::TypePredicatesRejectInvalidArgumentsAndOffThreadCalls()
        {
            TestCleanupWrapper cleanup;

            // The rejected calls are expected failures.
            DisableErrorReportingScopeGuard disableErrorReporting;

            const auto presentTemporary = CreateTemporaryInstance(c_isTypePresent);
            const auto notPresentTemporary = CreateTemporaryInstance(c_isTypeNotPresent);
            PredicatePair predicates;
            BindPredicates(m_tap, presentTemporary, notPresentTemporary, predicates);

            IXamlPredicateAbi* const predicateObjects[] = { predicates.isTypePresent.Get(), predicates.isTypeNotPresent.Get() };
            const wchar_t* const names[] = { L"IsTypePresent", L"IsTypeNotPresent" };
            // The answer a valid evaluation of the present type gives.
            const bool validResults[] = { true, false };

            for (int i = 0; i < 2; ++i)
            {
                IXamlPredicateAbi* predicate = predicateObjects[i];
                LOG_OUTPUT(L"%s: invalid arguments.", names[i]);

                // A null argument list is rejected before any result is written, so a failed call never reports true.
                HRESULT nullArgumentsHr = E_PENDING;
                BOOLEAN nullArgumentsResult = FALSE;
                RunOnUIThread([&]()
                {
                    nullArgumentsHr = predicate->Evaluate(nullptr, &nullArgumentsResult);
                });
                VERIFY_ARE_EQUAL(E_INVALIDARG, nullArgumentsHr);
                VERIFY_IS_FALSE(!!nullArgumentsResult);

                // A null result pointer is rejected.
                HRESULT nullResultHr = E_PENDING;
                RunOnUIThread([&]()
                {
                    auto arguments = MakeArguments({ c_presentType });
                    nullResultHr = predicate->Evaluate(reinterpret_cast<IInspectable*>(arguments), nullptr);
                });
                VERIFY_ARE_EQUAL(E_INVALIDARG, nullResultHr);

                // The predicate takes exactly one argument; the result is reset to false on failure.
                const std::vector<std::wstring> noArguments;
                const auto none = EvaluateOnUIThread(predicate, noArguments, TRUE);
                VERIFY_ARE_EQUAL(E_INVALIDARG, none.hr);
                VERIFY_IS_FALSE(!!none.result);
                const auto two = EvaluateOnUIThread(predicate, { c_presentType, c_presentType }, TRUE);
                VERIFY_ARE_EQUAL(E_INVALIDARG, two.hr);
                VERIFY_IS_FALSE(!!two.result);

                // The objects belong to the UI thread, so a thread without XAML cannot evaluate them.
                LOG_OUTPUT(L"%s: evaluation from a thread without XAML.", names[i]);
                HRESULT offThreadHr = E_PENDING;
                BOOLEAN offThreadResult = TRUE;
                std::thread offThread([&]()
                {
                    auto arguments = MakeArguments({ c_presentType });
                    offThreadHr = predicate->Evaluate(reinterpret_cast<IInspectable*>(arguments), &offThreadResult);
                });
                offThread.join();
                VERIFY_ARE_EQUAL(RPC_E_WRONG_THREAD, offThreadHr);
                VERIFY_IS_FALSE(!!offThreadResult, L"A call that failed on the wrong thread does not report a present type.");

                // A valid evaluation still works after the failures, and gives the right answer.
                const auto valid = EvaluateOnUIThread(predicate, { c_presentType }, validResults[i] ? FALSE : TRUE);
                VERIFY_ARE_EQUAL(S_OK, valid.hr);
                VERIFY_ARE_EQUAL(validResults[i], !!valid.result);
            }
        }

        void XamlPredicateWrapperDiagnosticsIntegrationTests::TypePredicateEvaluationWritesPublicApiCallEvents()
        {
            TestCleanupWrapper cleanup;

            // The rejected call is an expected failure.
            DisableErrorReportingScopeGuard disableErrorReporting;

            const auto presentTemporary = CreateTemporaryInstance(c_isTypePresent);
            const auto notPresentTemporary = CreateTemporaryInstance(c_isTypeNotPresent);
            PredicatePair predicates;
            BindPredicates(m_tap, presentTemporary, notPresentTemporary, predicates);

            // Each generated Evaluate writes a PublicApiCall start event (HR 0) when it is entered and a stop event with its
            // HRESULT when it returns, while the Xaml provider is enabled. The observer waits for both events of each call
            // (matched by their IsStart field), so each is pinned to the method and HRESULT. It runs each call twice, once
            // per event.
            TraceConsumerSession traceSession(WINDOWS_UI_XAML_ETW_PROVIDER);
            TraceConsumer::EnableTracingByEventId(ApiFunctionCallStart_value);

            std::vector<std::pair<std::wstring, PublicApiCallObservation>> observations;
            const auto expectApiCallEvents = [&](const wchar_t* label, const wchar_t* methodName, HRESULT hr, const std::function<void()>& action)
            {
                observations.emplace_back(label, ObservePublicApiCallStartAndStop(label, methodName, hr, action));
            };

            Evaluation presentEvaluation;
            Evaluation notPresentEvaluation;
            Evaluation rejected;
            Evaluation notPresentRejected;
            expectApiCallEvents(L"IsTypePresent.Evaluate", L"IsTypePresent_Evaluate", S_OK, [&]()
            {
                presentEvaluation = EvaluateOnUIThread(predicates.isTypePresent.Get(), { c_presentType });
            });
            expectApiCallEvents(L"IsTypeNotPresent.Evaluate", L"IsTypeNotPresent_Evaluate", S_OK, [&]()
            {
                notPresentEvaluation = EvaluateOnUIThread(predicates.isTypeNotPresent.Get(), { c_absentType });
            });
            // A rejected call writes a stop event that carries the failure HRESULT.
            expectApiCallEvents(L"IsTypePresent.Evaluate (two arguments)", L"IsTypePresent_Evaluate", E_INVALIDARG, [&]()
            {
                rejected = EvaluateOnUIThread(predicates.isTypePresent.Get(), { c_presentType, c_presentType }, TRUE);
            });
            expectApiCallEvents(L"IsTypeNotPresent.Evaluate (no arguments)", L"IsTypeNotPresent_Evaluate", E_INVALIDARG, [&]()
            {
                notPresentRejected = EvaluateOnUIThread(predicates.isTypeNotPresent.Get(), std::vector<std::wstring>(), TRUE);
            });

            traceSession.Stop();

            VERIFY_ARE_EQUAL(S_OK, presentEvaluation.hr);
            VERIFY_IS_TRUE(!!presentEvaluation.result, L"A known type is reported as present.");
            VERIFY_ARE_EQUAL(S_OK, notPresentEvaluation.hr);
            VERIFY_IS_TRUE(!!notPresentEvaluation.result, L"An unknown type is reported as not present.");
            VERIFY_ARE_EQUAL(E_INVALIDARG, rejected.hr);
            VERIFY_IS_FALSE(!!rejected.result, L"A rejected evaluation reports false.");
            VERIFY_ARE_EQUAL(E_INVALIDARG, notPresentRejected.hr);
            VERIFY_IS_FALSE(!!notPresentRejected.result, L"A rejected evaluation reports false.");

            for (const auto& observation : observations)
            {
                const std::wstring startMessage = observation.first + L": start event with HR 0";
                const std::wstring stopMessage = observation.first + L": stop event with the call's HRESULT";
                VERIFY_IS_TRUE(observation.second.startObserved, startMessage.c_str());
                VERIFY_IS_TRUE(observation.second.stopObserved, stopMessage.c_str());
            }
        }
    }
} } } } }
