// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "RichEditBoxCoverageIntegrationTests.h"

#include <cmath>
#include <XamlTailored.h>
#include <TestEvent.h>
#include <SafeEventRegistration.h>
#include <TestCleanupWrapper.h>
#include <FocusTestHelper.h>
#include <DisableErrorReportingScopeGuard.h>
#include <TextCoverageTestHelpers.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;
using namespace TextCoverageTestHelpers;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace RichEditBox {

    namespace
    {
        using AlternativesOperation = wf::IAsyncOperation<wfc::IVectorView<Platform::String^>^>;

        // Loads a RichEditBox (configured on the UI thread) at the top-left of the window and gives it keyboard focus.
        xaml_controls::RichEditBox^ LoadFocusedRichEditBox(const std::function<void(xaml_controls::RichEditBox^)>& configure)
        {
            xaml_controls::RichEditBox^ box = nullptr;
            RunOnUIThread([&]()
            {
                auto root = ref new xaml_controls::StackPanel();
                root->VerticalAlignment = xaml::VerticalAlignment::Top;
                root->HorizontalAlignment = xaml::HorizontalAlignment::Left;
                box = ref new xaml_controls::RichEditBox();
                configure(box);
                root->Children->Append(box);
                TestServices::WindowHelper->WindowContent = root;
            });
            TestServices::WindowHelper->WaitForIdle();
            FocusTestHelper::EnsureFocus(box, xaml::FocusState::Keyboard);
            TestServices::WindowHelper->WaitForIdle();
            return box;
        }

        Platform::String^ GetDocumentText(xaml_controls::RichEditBox^ box)
        {
            Platform::String^ text = nullptr;
            box->Document->GetText(Microsoft::UI::Text::TextGetOptions::None, &text);
            return text;
        }
    }

    bool RichEditBoxCoverageIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool RichEditBoxCoverageIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool RichEditBoxCoverageIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void RichEditBoxCoverageIntegrationTests::VerifyGetLinguisticAlternativesAsyncWithoutComposition()
    {
        TestCleanupWrapper cleanup;
        DisableErrorReportingScopeGuard disableErrors; // a second Completed assignment and Status after Close are expected to fail
        auto box = LoadFocusedRichEditBox([](xaml_controls::RichEditBox^ richEditBox)
        {
            richEditBox->Width = 200;
            richEditBox->Document->SetText(Microsoft::UI::Text::TextSetOptions::None, L"Hello world");
        });

        RunOnUIThread([&]()
        {
            Platform::String^ textBefore = GetDocumentText(box);
            AlternativesOperation^ first = box->GetLinguisticAlternativesAsync();
            AlternativesOperation^ second = box->GetLinguisticAlternativesAsync();
            VERIFY_IS_NOT_NULL(first);
            VERIFY_IS_NOT_NULL(second);
            if (!first || !second)
            {
                return;
            }

            LOG_OUTPUT(L"Without a composition the operation is already completed when it is returned.");
            VERIFY_ARE_EQUAL(static_cast<int>(wf::AsyncStatus::Completed), static_cast<int>(first->Status));
            VERIFY_ARE_EQUAL(S_OK, first->ErrorCode.Value);
            VERIFY_ARE_NOT_EQUAL(first->Id, second->Id);

            HSTRING className = nullptr;
            VERIFY_SUCCEEDED(reinterpret_cast<IInspectable*>(first)->GetRuntimeClassName(&className));
            LOG_OUTPUT(L"Runtime class name: %s", ::WindowsGetStringRawBuffer(className, nullptr));
            VERIFY_IS_TRUE(::WindowsGetStringLen(className) > 0);
            ::WindowsDeleteString(className);

            LOG_OUTPUT(L"A Completed handler assigned after completion is invoked once, synchronously.");
            auto calls = std::make_shared<int>(0);
            auto lastSender = std::make_shared<uintptr_t>(0);
            auto lastStatus = std::make_shared<int>(-1);
            auto handler = ref new wf::AsyncOperationCompletedHandler<wfc::IVectorView<Platform::String^>^>(
                [calls, lastSender, lastStatus](AlternativesOperation^ sender, wf::AsyncStatus status)
                {
                    ++*calls;
                    *lastSender = GetIdentity(sender);
                    *lastStatus = static_cast<int>(status);
                });
            first->Completed = handler;
            VERIFY_ARE_EQUAL(1, *calls);
            VERIFY_ARE_EQUAL(GetIdentity(first), *lastSender);
            VERIFY_ARE_EQUAL(static_cast<int>(wf::AsyncStatus::Completed), *lastStatus);

            bool reassignmentRejected = false;
            try
            {
                first->Completed = handler;
            }
            catch (Platform::Exception^)
            {
                reassignmentRejected = true;
            }
            VERIFY_IS_TRUE(reassignmentRejected);
            VERIFY_ARE_EQUAL(1, *calls);

            // GetResults is called exactly once: the operation hands out its result without an extra reference.
            auto results = first->GetResults();
            VERIFY_IS_NOT_NULL(results);
            VERIFY_ARE_EQUAL(0u, results ? results->Size : 1u);
            VERIFY_ARE_EQUAL(0, Platform::String::CompareOrdinal(textBefore, GetDocumentText(box)));

            first->Cancel();
            VERIFY_ARE_EQUAL(static_cast<int>(wf::AsyncStatus::Completed), static_cast<int>(first->Status));

            first->Close();
            HRESULT statusAfterClose = S_OK;
            try
            {
                (void)first->Status;
            }
            catch (Platform::Exception^ e)
            {
                statusAfterClose = e->HResult;
            }
            LOG_OUTPUT(L"Status after Close: 0x%08x", statusAfterClose);
            VERIFY_IS_TRUE(statusAfterClose == E_ILLEGAL_METHOD_CALL || statusAfterClose == RO_E_CLOSED);

            // The second operation's result is retrieved exactly once too: Close does not release a result that was never
            // handed out.
            VERIFY_ARE_EQUAL(static_cast<int>(wf::AsyncStatus::Completed), static_cast<int>(second->Status));
            auto secondResults = second->GetResults();
            VERIFY_IS_NOT_NULL(secondResults);
            VERIFY_ARE_EQUAL(0u, secondResults ? secondResults->Size : 1u);
            second->Close();
        });
    }

    void RichEditBoxCoverageIntegrationTests::VerifyExplicitHeightChangeWhileFocusedSkipsAnimation()
    {
        TestCleanupWrapper cleanup;
        auto box = LoadFocusedRichEditBox([](xaml_controls::RichEditBox^ richEditBox)
        {
            richEditBox->Width = 200;
            richEditBox->Height = 60;
            richEditBox->AcceptsReturn = true;
            richEditBox->TextWrapping = xaml::TextWrapping::Wrap;
        });

        auto sizes = std::make_shared<std::vector<std::pair<float, float>>>();
        auto sizeChangedRegistration = CreateSafeEventRegistration(xaml_controls::RichEditBox, SizeChanged);
        RunOnUIThread([&]()
        {
            VERIFY_ARE_NOT_EQUAL(xaml::FocusState::Unfocused, box->FocusState);
            sizeChangedRegistration.Attach(box, ref new xaml::SizeChangedEventHandler([sizes](Platform::Object^, xaml::SizeChangedEventArgs^ args)
            {
                sizes->emplace_back(args->PreviousSize.Height, args->NewSize.Height);
            }));
            box->Height = 120;
        });
        TestServices::WindowHelper->WaitForIdle();
        ::Sleep(300); // longer than the 100 ms growth animation, in case one was started
        TestServices::WindowHelper->WaitForIdle();

        RunOnUIThread([&]()
        {
            VERIFY_ARE_EQUAL(120.0, box->ActualHeight);
            auto local = dynamic_cast<wf::IPropertyValue^>(box->ReadLocalValue(xaml::FrameworkElement::HeightProperty));
            VERIFY_IS_NOT_NULL(local);
            VERIFY_ARE_EQUAL(120.0, local ? local->GetDouble() : 0.0);
            VERIFY_ARE_EQUAL(1u, static_cast<unsigned>(sizes->size()));
            if (sizes->size() == 1)
            {
                VERIFY_ARE_EQUAL(60.0f, (*sizes)[0].first);
                VERIFY_ARE_EQUAL(120.0f, (*sizes)[0].second);
            }
        });

        // Auto height without wrapping or AcceptsReturn: the box shrinks to its content and grows with MinHeight in one
        // step each, and Height stays auto (no animation of Height).
        float previous = 120.0f;
        for (double minHeight : { 0.0, 150.0 })
        {
            RunOnUIThread([&]()
            {
                sizes->clear();
                box->AcceptsReturn = false;
                box->TextWrapping = xaml::TextWrapping::NoWrap;
                box->ClearValue(xaml::FrameworkElement::HeightProperty);
                box->MinHeight = minHeight;
            });
            TestServices::WindowHelper->WaitForIdle();
            ::Sleep(300);
            TestServices::WindowHelper->WaitForIdle();
            RunOnUIThread([&]()
            {
                const double actual = box->ActualHeight;
                LOG_OUTPUT(L"MinHeight %.0f: ActualHeight %.2f, Height %.2f, %u SizeChanged.", minHeight, actual, box->Height, static_cast<unsigned>(sizes->size()));
                VERIFY_IS_TRUE(std::isnan(box->Height));
                VERIFY_ARE_EQUAL(1u, static_cast<unsigned>(sizes->size()));
                if (minHeight > 0)
                {
                    // Layout rounding can move the height by up to half a physical pixel at non-integral display scales.
                    VERIFY_IS_LESS_THAN(std::abs(actual - minHeight), 0.5);
                }
                else
                {
                    VERIFY_IS_LESS_THAN(actual, 100.0);
                }
                if (sizes->size() == 1)
                {
                    VERIFY_ARE_EQUAL(previous, (*sizes)[0].first);
                    VERIFY_ARE_EQUAL(static_cast<float>(actual), (*sizes)[0].second);
                }
                previous = static_cast<float>(actual);
            });
        }
        RunOnUIThread([&]() { sizeChangedRegistration.Detach(); });
    }

}}}}}}
