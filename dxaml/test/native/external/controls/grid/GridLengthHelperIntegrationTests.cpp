// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "GridLengthHelperIntegrationTests.h"

#include <TestCleanupWrapper.h>
#include <XamlTailored.h>
#include <Microsoft.UI.Xaml.h>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests { namespace Controls { namespace Grid {

    namespace
    {
        xaml::GridLength MakeLength(double value, xaml::GridUnitType type)
        {
            xaml::GridLength length;
            length.Value = value;
            length.GridUnitType = type;
            return length;
        }

        ABI::Microsoft::UI::Xaml::GridLength MakeAbiLength(double value, ABI::Microsoft::UI::Xaml::GridUnitType type)
        {
            ABI::Microsoft::UI::Xaml::GridLength length = {};
            length.Value = value;
            length.GridUnitType = type;
            return length;
        }

        struct EqualsCase
        {
            const wchar_t* description;
            xaml::GridLength first;
            xaml::GridLength second;
            bool expected;
        };

        struct UnitTypeCase
        {
            const wchar_t* description;
            xaml::GridLength length;
            bool isAbsolute;
            bool isAuto;
            bool isStar;
        };
    }

    bool GridLengthHelperIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool GridLengthHelperIntegrationTests::TestSetup()
    {
        TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool GridLengthHelperIntegrationTests::TestCleanup()
    {
        TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void GridLengthHelperIntegrationTests::VerifyEqualsComparesUnitTypeAndValue()
    {
        TestCleanupWrapper cleanup;

        RunOnUIThread([&]()
        {
            const EqualsCase cases[] =
            {
                { L"same pixel value",                  MakeLength(100, xaml::GridUnitType::Pixel),  MakeLength(100, xaml::GridUnitType::Pixel),   true },
                { L"pixel values differ by 0.5",        MakeLength(100, xaml::GridUnitType::Pixel),  MakeLength(100.5, xaml::GridUnitType::Pixel), false },
                { L"zero and negative zero pixels",     MakeLength(0.0, xaml::GridUnitType::Pixel),  MakeLength(-0.0, xaml::GridUnitType::Pixel),  true },
                { L"same star weight",                  MakeLength(1, xaml::GridUnitType::Star),     MakeLength(1, xaml::GridUnitType::Star),      true },
                { L"different star weights",            MakeLength(1, xaml::GridUnitType::Star),     MakeLength(2, xaml::GridUnitType::Star),      false },
                { L"auto ignores the value",            MakeLength(1, xaml::GridUnitType::Auto),     MakeLength(5, xaml::GridUnitType::Auto),      true },
                { L"auto ignores a zero value",         MakeLength(0, xaml::GridUnitType::Auto),     MakeLength(1, xaml::GridUnitType::Auto),      true },
                { L"same value, pixel vs star",         MakeLength(1, xaml::GridUnitType::Pixel),    MakeLength(1, xaml::GridUnitType::Star),      false },
                { L"same value, auto vs pixel",         MakeLength(1, xaml::GridUnitType::Auto),     MakeLength(1, xaml::GridUnitType::Pixel),     false },
                { L"same value, star vs auto",          MakeLength(1, xaml::GridUnitType::Star),     MakeLength(1, xaml::GridUnitType::Auto),      false },
                { L"factory pixels vs literal",         xaml::GridLengthHelper::FromPixels(42),     MakeLength(42, xaml::GridUnitType::Pixel),    true },
                { L"factory auto vs literal auto",      xaml::GridLengthHelper::Auto,                MakeLength(7, xaml::GridUnitType::Auto),      true },
                { L"factory star vs factory pixels",    xaml::GridLengthHelper::FromValueAndType(3, xaml::GridUnitType::Star), xaml::GridLengthHelper::FromPixels(3), false },
            };

            for (const auto& testCase : cases)
            {
                const bool forward = xaml::GridLengthHelper::Equals(testCase.first, testCase.second);
                const bool backward = xaml::GridLengthHelper::Equals(testCase.second, testCase.first);
                LOG_OUTPUT(L"%s: Equals = %d / %d (expected %d)", testCase.description, forward, backward, testCase.expected);
                VERIFY_ARE_EQUAL(testCase.expected, forward);
                VERIFY_ARE_EQUAL(testCase.expected, backward);
            }

            // A valid length always equals itself.
            const auto pixel = MakeLength(12.25, xaml::GridUnitType::Pixel);
            VERIFY_IS_TRUE(xaml::GridLengthHelper::Equals(pixel, pixel));
            const auto star = MakeLength(0, xaml::GridUnitType::Star);
            VERIFY_IS_TRUE(xaml::GridLengthHelper::Equals(star, star));
        });
    }

    void GridLengthHelperIntegrationTests::VerifyIsAbsoluteIsAutoIsStarClassifyUnitType()
    {
        TestCleanupWrapper cleanup;

        RunOnUIThread([&]()
        {
            const UnitTypeCase cases[] =
            {
                { L"pixel 0",              MakeLength(0, xaml::GridUnitType::Pixel),     true,  false, false },
                { L"pixel 250",            MakeLength(250, xaml::GridUnitType::Pixel),   true,  false, false },
                { L"auto (value 1)",       MakeLength(1, xaml::GridUnitType::Auto),      false, true,  false },
                { L"auto (value 0)",       MakeLength(0, xaml::GridUnitType::Auto),      false, true,  false },
                { L"star 0",               MakeLength(0, xaml::GridUnitType::Star),      false, false, true  },
                { L"star 3",               MakeLength(3, xaml::GridUnitType::Star),      false, false, true  },
                { L"factory Auto",         xaml::GridLengthHelper::Auto,                 false, true,  false },
                { L"factory FromPixels",   xaml::GridLengthHelper::FromPixels(8),        true,  false, false },
            };

            for (const auto& testCase : cases)
            {
                const bool isAbsolute = xaml::GridLengthHelper::GetIsAbsolute(testCase.length);
                const bool isAuto = xaml::GridLengthHelper::GetIsAuto(testCase.length);
                const bool isStar = xaml::GridLengthHelper::GetIsStar(testCase.length);
                LOG_OUTPUT(L"%s: absolute=%d auto=%d star=%d", testCase.description, isAbsolute, isAuto, isStar);
                VERIFY_ARE_EQUAL(testCase.isAbsolute, isAbsolute);
                VERIFY_ARE_EQUAL(testCase.isAuto, isAuto);
                VERIFY_ARE_EQUAL(testCase.isStar, isStar);
            }
        });
    }

    void GridLengthHelperIntegrationTests::VerifyGridLengthHelperAbiNullOutParams()
    {
        TestCleanupWrapper cleanup;

        RunOnUIThread([&]()
        {
            Microsoft::WRL::ComPtr<ABI::Microsoft::UI::Xaml::IGridLengthHelperStatics> statics;
            VERIFY_SUCCEEDED(RoGetActivationFactory(
                Microsoft::WRL::Wrappers::HStringReference(L"Microsoft.UI.Xaml.GridLengthHelper").Get(),
                IID_PPV_ARGS(&statics)));
            VERIFY_IS_NOT_NULL(statics.Get());

            const auto pixel = MakeAbiLength(10, ABI::Microsoft::UI::Xaml::GridUnitType_Pixel);
            const auto otherPixel = MakeAbiLength(11, ABI::Microsoft::UI::Xaml::GridUnitType_Pixel);
            const auto star = MakeAbiLength(10, ABI::Microsoft::UI::Xaml::GridUnitType_Star);
            const auto autoLength = MakeAbiLength(1, ABI::Microsoft::UI::Xaml::GridUnitType_Auto);

            LOG_OUTPUT(L"A null result pointer is rejected.");
            VERIFY_ARE_EQUAL(E_POINTER, statics->Equals(pixel, pixel, nullptr));
            VERIFY_ARE_EQUAL(E_POINTER, statics->GetIsAbsolute(pixel, nullptr));
            VERIFY_ARE_EQUAL(E_POINTER, statics->GetIsAuto(autoLength, nullptr));
            VERIFY_ARE_EQUAL(E_POINTER, statics->GetIsStar(star, nullptr));

            LOG_OUTPUT(L"Valid result pointers receive the comparison and classification.");
            ::boolean result = TRUE;
            VERIFY_SUCCEEDED(statics->Equals(pixel, otherPixel, &result));
            VERIFY_IS_FALSE(!!result);
            result = FALSE;
            VERIFY_SUCCEEDED(statics->Equals(pixel, pixel, &result));
            VERIFY_IS_TRUE(!!result);
            result = TRUE;
            VERIFY_SUCCEEDED(statics->Equals(pixel, star, &result));
            VERIFY_IS_FALSE(!!result);

            result = FALSE;
            VERIFY_SUCCEEDED(statics->GetIsAbsolute(pixel, &result));
            VERIFY_IS_TRUE(!!result);
            result = TRUE;
            VERIFY_SUCCEEDED(statics->GetIsAbsolute(star, &result));
            VERIFY_IS_FALSE(!!result);

            result = FALSE;
            VERIFY_SUCCEEDED(statics->GetIsAuto(autoLength, &result));
            VERIFY_IS_TRUE(!!result);
            result = TRUE;
            VERIFY_SUCCEEDED(statics->GetIsAuto(pixel, &result));
            VERIFY_IS_FALSE(!!result);

            result = FALSE;
            VERIFY_SUCCEEDED(statics->GetIsStar(star, &result));
            VERIFY_IS_TRUE(!!result);
            result = TRUE;
            VERIFY_SUCCEEDED(statics->GetIsStar(autoLength, &result));
            VERIFY_IS_FALSE(!!result);
        });
    }

} } } } } }
