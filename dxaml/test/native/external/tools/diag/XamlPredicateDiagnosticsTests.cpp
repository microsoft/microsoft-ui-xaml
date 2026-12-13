// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"

#include "XamlPredicateDiagnosticsTests.h"
#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <DisableErrorReportingScopeGuard.h>
#include <collection.h>
#include <string>
#include <vector>

using namespace Microsoft::UI::Xaml;
using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Tools {
    namespace XamlDiagnostics {

        namespace
        {
            // The internal Microsoft.UI.Xaml.Markup.IXamlPredicate interface (XamlOM) that the conditional XAML predicate
            // classes implement: Evaluate takes an IVectorView<HSTRING> of arguments and returns a Boolean. It is in no
            // public header or projection and the predicate classes are not activatable, so they are reached through
            // XAML Diagnostics; every use first queries the object for this IID and VERIFYs the result.
            struct __declspec(uuid("9d571fda-ed2c-42c7-9f0f-e201180fbb96")) __declspec(novtable) IXamlPredicateAbi : public IInspectable
            {
                virtual HRESULT STDMETHODCALLTYPE Evaluate(IInspectable* arguments, BOOLEAN* returnValue) = 0;
            };

            constexpr wchar_t c_isPropertyPresent[] = L"Microsoft.UI.Xaml.Markup.IsPropertyPresent";
            constexpr wchar_t c_isPropertyNotPresent[] = L"Microsoft.UI.Xaml.Markup.IsPropertyNotPresent";
            constexpr wchar_t c_isApiContractPresent[] = L"Microsoft.UI.Xaml.Markup.IsApiContractPresent";
            constexpr wchar_t c_isApiContractNotPresent[] = L"Microsoft.UI.Xaml.Markup.IsApiContractNotPresent";

            // A type and property present on every supported Windows build, and a contract that has existed since Windows 10.
            constexpr wchar_t c_presentType[] = L"Windows.Foundation.Uri";
            constexpr wchar_t c_presentProperty[] = L"Host";
            constexpr wchar_t c_absentProperty[] = L"NoSuchPropertyForXamlPredicateTests";
            constexpr wchar_t c_presentContract[] = L"Windows.Foundation.UniversalApiContract";
            constexpr wchar_t c_absentContract[] = L"Contoso.NoSuchContractForXamlPredicateTests";

            struct Evaluation
            {
                HRESULT hr = E_PENDING;
                BOOLEAN result = FALSE;
            };

            // A predicate object created through XAML Diagnostics. The object belongs to the UI thread, so it is
            // evaluated and released there.
            class Predicate
            {
            public:
                Predicate(const wrl::ComPtr<IXamlDiagnosticsTap>& tap, InstanceHandle handle)
                {
                    VERIFY_SUCCEEDED(tap->GetIInspectableFromHandle(handle, &m_inspectable));
                    VERIFY_SUCCEEDED(m_inspectable.As(&m_predicate));
                }

                ~Predicate()
                {
                    try
                    {
                        RunOnUIThread([&]()
                        {
                            m_predicate.Reset();
                            m_inspectable.Reset();
                        });
                    }
                    catch (...)
                    {
                        LOG_OUTPUT(L"Failed to release a predicate on the UI thread.");
                    }
                }

                Predicate(const Predicate&) = delete;
                Predicate& operator=(const Predicate&) = delete;

                // The initial result is the opposite of the expected one, so a call that does not write it is detected.
                Evaluation Evaluate(const std::vector<std::wstring>& items, BOOLEAN initialResult)
                {
                    Evaluation evaluation;
                    evaluation.result = initialResult;
                    RunOnUIThread([&]()
                    {
                        auto vector = ref new Platform::Collections::Vector<Platform::String^>();
                        for (const auto& item : items)
                        {
                            vector->Append(ref new Platform::String(item.c_str()));
                        }
                        auto arguments = vector->GetView();
                        evaluation.hr = m_predicate->Evaluate(reinterpret_cast<IInspectable*>(arguments), &evaluation.result);
                    });
                    return evaluation;
                }

            private:
                wrl::ComPtr<IInspectable> m_inspectable;
                wrl::ComPtr<IXamlPredicateAbi> m_predicate;
            };

            std::wstring Describe(const std::vector<std::wstring>& items)
            {
                std::wstring text;
                for (const auto& item : items)
                {
                    text += (text.empty() ? L"" : L", ") + item;
                }
                return text;
            }

            // Evaluates a Present/NotPresent pair and checks both against the expected answer.
            void VerifyPair(Predicate& present, Predicate& notPresent, const std::vector<std::wstring>& items, bool expected)
            {
                const auto arguments = Describe(items);
                const auto presentEvaluation = present.Evaluate(items, expected ? FALSE : TRUE);
                const auto notPresentEvaluation = notPresent.Evaluate(items, expected ? TRUE : FALSE);
                LOG_OUTPUT(L"(%s): Present -> 0x%08X %d, NotPresent -> 0x%08X %d, expected present %d", arguments.c_str(),
                    presentEvaluation.hr, presentEvaluation.result, notPresentEvaluation.hr, notPresentEvaluation.result, expected ? 1 : 0);
                VERIFY_ARE_EQUAL(S_OK, presentEvaluation.hr, arguments.c_str());
                VERIFY_ARE_EQUAL(expected, !!presentEvaluation.result, arguments.c_str());
                VERIFY_ARE_EQUAL(S_OK, notPresentEvaluation.hr, arguments.c_str());
                VERIFY_ARE_EQUAL(!expected, !!notPresentEvaluation.result, arguments.c_str());
            }

            void VerifyRejected(Predicate& predicate, const wchar_t* name, const std::vector<std::wstring>& items)
            {
                const auto evaluation = predicate.Evaluate(items, FALSE);
                LOG_OUTPUT(L"%s with %u argument(s) -> 0x%08X", name, static_cast<unsigned int>(items.size()), evaluation.hr);
                VERIFY_ARE_EQUAL(E_INVALIDARG, evaluation.hr, name);
            }
        }

        bool XamlPredicateDiagnosticsTests::ClassSetup()
        {
            CommonTestSetupHelper::CommonTestClassSetup();
            return true;
        }

        bool XamlPredicateDiagnosticsTests::TestSetup()
        {
            TestServices::WindowHelper->InitializeXaml();
            return EnsureTapLoaded();
        }

        bool XamlPredicateDiagnosticsTests::TestCleanup()
        {
            TestServices::WindowHelper->ShutdownXaml();
            TestServices::WindowHelper->VerifyTestCleanup();
            return true;
        }

        void XamlPredicateDiagnosticsTests::PropertyAndApiContractPredicatesMatchApiInformation()
        {
            TestCleanupWrapper cleanup;

            // The expected answers come from the platform's API information.
            bool presentPropertyIsKnown = false;
            bool absentPropertyIsKnown = true;
            bool contractMajorIsKnown = false;
            bool contractMajorMinorIsKnown = false;
            bool absentContractIsKnown = true;
            // The highest installed major version N of the contract, so that version arguments discriminate:
            // N and N.0 are present, N.65535 and 65535 are not.
            unsigned short highestMajor = 0;
            bool highestMajorIsKnown = false;
            bool highestMajorZeroIsKnown = false;
            bool highestMajorMaxMinorIsKnown = true;
            bool maxMajorIsKnown = true;
            bool maxMajorZeroIsKnown = true;
            RunOnUIThread([&]()
            {
                using ::Windows::Foundation::Metadata::ApiInformation;
                presentPropertyIsKnown = ApiInformation::IsPropertyPresent(ref new Platform::String(c_presentType), ref new Platform::String(c_presentProperty));
                absentPropertyIsKnown = ApiInformation::IsPropertyPresent(ref new Platform::String(c_presentType), ref new Platform::String(c_absentProperty));
                contractMajorIsKnown = ApiInformation::IsApiContractPresent(ref new Platform::String(c_presentContract), 1);
                contractMajorMinorIsKnown = ApiInformation::IsApiContractPresent(ref new Platform::String(c_presentContract), 1, 0);
                absentContractIsKnown = ApiInformation::IsApiContractPresent(ref new Platform::String(c_absentContract), 1);

                auto contract = ref new Platform::String(c_presentContract);
                while (highestMajor < 1000 && ApiInformation::IsApiContractPresent(contract, static_cast<unsigned short>(highestMajor + 1)))
                {
                    ++highestMajor;
                }
                highestMajorIsKnown = ApiInformation::IsApiContractPresent(contract, highestMajor);
                highestMajorZeroIsKnown = ApiInformation::IsApiContractPresent(contract, highestMajor, 0);
                highestMajorMaxMinorIsKnown = ApiInformation::IsApiContractPresent(contract, highestMajor, 65535);
                maxMajorIsKnown = ApiInformation::IsApiContractPresent(contract, 65535);
                maxMajorZeroIsKnown = ApiInformation::IsApiContractPresent(contract, 65535, 0);
            });
            VERIFY_IS_TRUE(presentPropertyIsKnown, L"Precondition: ApiInformation reports Uri.Host.");
            VERIFY_IS_FALSE(absentPropertyIsKnown, L"Precondition: ApiInformation does not report the made-up property.");
            VERIFY_IS_TRUE(contractMajorIsKnown, L"Precondition: ApiInformation reports UniversalApiContract 1.");
            VERIFY_IS_TRUE(contractMajorMinorIsKnown, L"Precondition: ApiInformation reports UniversalApiContract 1.0.");
            VERIFY_IS_FALSE(absentContractIsKnown, L"Precondition: ApiInformation does not report the made-up contract.");
            LOG_OUTPUT(L"Highest installed UniversalApiContract major version: %u", static_cast<unsigned int>(highestMajor));
            VERIFY_IS_TRUE(highestMajor >= 1 && highestMajor < 1000, L"Precondition: a highest installed major version was found.");
            VERIFY_IS_TRUE(highestMajorIsKnown, L"Precondition: ApiInformation reports the highest major version.");
            VERIFY_IS_TRUE(highestMajorZeroIsKnown, L"Precondition: ApiInformation reports the highest major version with minor 0.");
            VERIFY_IS_FALSE(highestMajorMaxMinorIsKnown, L"Precondition: ApiInformation does not report the highest major version with minor 65535.");
            VERIFY_IS_FALSE(maxMajorIsKnown, L"Precondition: ApiInformation does not report major version 65535.");
            VERIFY_IS_FALSE(maxMajorZeroIsKnown, L"Precondition: ApiInformation does not report version 65535.0.");
            const auto highestMajorText = std::to_wstring(highestMajor);

            const auto propertyPresentInstance = CreateTemporaryInstance(c_isPropertyPresent);
            const auto propertyNotPresentInstance = CreateTemporaryInstance(c_isPropertyNotPresent);
            const auto contractPresentInstance = CreateTemporaryInstance(c_isApiContractPresent);
            const auto contractNotPresentInstance = CreateTemporaryInstance(c_isApiContractNotPresent);
            Predicate propertyPresent(m_tap, propertyPresentInstance.Handle);
            Predicate propertyNotPresent(m_tap, propertyNotPresentInstance.Handle);
            Predicate contractPresent(m_tap, contractPresentInstance.Handle);
            Predicate contractNotPresent(m_tap, contractNotPresentInstance.Handle);

            LOG_OUTPUT(L"Property predicates: (type, property).");
            VerifyPair(propertyPresent, propertyNotPresent, { c_presentType, c_presentProperty }, presentPropertyIsKnown);
            VerifyPair(propertyPresent, propertyNotPresent, { c_presentType, c_absentProperty }, absentPropertyIsKnown);

            LOG_OUTPUT(L"Contract predicates: (contract, major) and (contract, major, minor).");
            VerifyPair(contractPresent, contractNotPresent, { c_presentContract, L"1" }, contractMajorIsKnown);
            VerifyPair(contractPresent, contractNotPresent, { c_presentContract, L"1", L"0" }, contractMajorMinorIsKnown);
            VerifyPair(contractPresent, contractNotPresent, { c_absentContract, L"1" }, absentContractIsKnown);

            LOG_OUTPUT(L"Contract predicates: the version arguments are honored.");
            VerifyPair(contractPresent, contractNotPresent, { c_presentContract, highestMajorText }, highestMajorIsKnown);
            VerifyPair(contractPresent, contractNotPresent, { c_presentContract, highestMajorText, L"0" }, highestMajorZeroIsKnown);
            VerifyPair(contractPresent, contractNotPresent, { c_presentContract, highestMajorText, L"65535" }, highestMajorMaxMinorIsKnown);
            VerifyPair(contractPresent, contractNotPresent, { c_presentContract, L"65535" }, maxMajorIsKnown);
            VerifyPair(contractPresent, contractNotPresent, { c_presentContract, L"65535", L"0" }, maxMajorZeroIsKnown);
        }

        void XamlPredicateDiagnosticsTests::PropertyAndApiContractPredicatesRejectWrongArgumentCounts()
        {
            TestCleanupWrapper cleanup;

            // The rejected calls are expected failures.
            DisableErrorReportingScopeGuard disableErrorReporting;

            const auto propertyPresentInstance = CreateTemporaryInstance(c_isPropertyPresent);
            const auto propertyNotPresentInstance = CreateTemporaryInstance(c_isPropertyNotPresent);
            const auto contractPresentInstance = CreateTemporaryInstance(c_isApiContractPresent);
            const auto contractNotPresentInstance = CreateTemporaryInstance(c_isApiContractNotPresent);
            Predicate propertyPresent(m_tap, propertyPresentInstance.Handle);
            Predicate propertyNotPresent(m_tap, propertyNotPresentInstance.Handle);
            Predicate contractPresent(m_tap, contractPresentInstance.Handle);
            Predicate contractNotPresent(m_tap, contractNotPresentInstance.Handle);

            // Property predicates take exactly (type, property).
            for (const auto& items : std::vector<std::vector<std::wstring>>{ {}, { c_presentType }, { c_presentType, c_presentProperty, L"extra" } })
            {
                VerifyRejected(propertyPresent, L"IsPropertyPresent", items);
                VerifyRejected(propertyNotPresent, L"IsPropertyNotPresent", items);
            }

            // Contract predicates take (contract, major) or (contract, major, minor).
            for (const auto& items : std::vector<std::vector<std::wstring>>{ {}, { c_presentContract }, { c_presentContract, L"1", L"0", L"0" } })
            {
                VerifyRejected(contractPresent, L"IsApiContractPresent", items);
                VerifyRejected(contractNotPresent, L"IsApiContractNotPresent", items);
            }

            LOG_OUTPUT(L"The rejected calls leave the predicates usable.");
            VerifyPair(propertyPresent, propertyNotPresent, { c_presentType, c_presentProperty }, true);
            VerifyPair(contractPresent, contractNotPresent, { c_presentContract, L"1" }, true);
        }
    }
} } } } }
