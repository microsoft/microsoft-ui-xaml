// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#include "pch.h"
#include "SizeHelperIntegrationTests.h"

#include <XamlTailored.h>
#include <TestCleanupWrapper.h>
#include <limits>

using namespace Microsoft::UI::Xaml::Tests::Common;
using namespace test_infra;

namespace Microsoft { namespace UI { namespace Xaml { namespace Tests {
    namespace Framework { namespace PropertySystem {

    namespace
    {
        wf::Size MakeSize(float width, float height)
        {
            wf::Size size;
            size.Width = width;
            size.Height = height;
            return size;
        }
    }

    bool SizeHelperIntegrationTests::ClassSetup()
    {
        CommonTestSetupHelper::CommonTestClassSetup();
        return true;
    }

    bool SizeHelperIntegrationTests::TestSetup()
    {
        test_infra::TestServices::WindowHelper->InitializeXaml();
        return true;
    }

    bool SizeHelperIntegrationTests::TestCleanup()
    {
        test_infra::TestServices::WindowHelper->ShutdownXaml();
        TestServices::WindowHelper->VerifyTestCleanup();
        return true;
    }

    void SizeHelperIntegrationTests::SizeHelperFromDimensionsBuildsSizeAndRejectsNegativeDimensions()
    {
        TestCleanupWrapper cleanup;

        RunOnUIThread([]()
        {
            const float infinity = std::numeric_limits<float>::infinity();
            const float cases[][2] = { { 12.5f, 30.0f }, { 0.0f, 0.0f }, { 0.0f, 4.0f }, { infinity, 1.0f } };

            for (const auto& dimensions : cases)
            {
                auto size = xaml::SizeHelper::FromDimensions(dimensions[0], dimensions[1]);
                LOG_OUTPUT(L"FromDimensions(%f, %f) = (%f, %f)", dimensions[0], dimensions[1], size.Width, size.Height);
                VERIFY_ARE_EQUAL(dimensions[0], size.Width);
                VERIFY_ARE_EQUAL(dimensions[1], size.Height);
                VERIFY_IS_FALSE(xaml::SizeHelper::GetIsEmpty(size));
            }

            LOG_OUTPUT(L"A negative width or height is rejected.");
            VERIFY_THROWS_WINRT(xaml::SizeHelper::FromDimensions(-1.0f, 5.0f), Platform::InvalidArgumentException^);
            VERIFY_THROWS_WINRT(xaml::SizeHelper::FromDimensions(5.0f, -0.5f), Platform::InvalidArgumentException^);
            VERIFY_THROWS_WINRT(xaml::SizeHelper::FromDimensions(-infinity, -infinity), Platform::InvalidArgumentException^);
        });
    }

    void SizeHelperIntegrationTests::SizeHelperGetIsEmptyTreatsOnlyNegativeDimensionsAsEmpty()
    {
        TestCleanupWrapper cleanup;

        RunOnUIThread([]()
        {
            auto empty = xaml::SizeHelper::Empty;
            VERIFY_IS_TRUE(empty.Width < 0.0f);
            VERIFY_IS_TRUE(empty.Height < 0.0f);
            VERIFY_IS_TRUE(xaml::SizeHelper::GetIsEmpty(empty));

            LOG_OUTPUT(L"A single negative dimension makes a size empty.");
            VERIFY_IS_TRUE(xaml::SizeHelper::GetIsEmpty(MakeSize(-1.0f, 5.0f)));
            VERIFY_IS_TRUE(xaml::SizeHelper::GetIsEmpty(MakeSize(5.0f, -0.25f)));

            LOG_OUTPUT(L"Zero-area and positive sizes are not empty.");
            VERIFY_IS_FALSE(xaml::SizeHelper::GetIsEmpty(MakeSize(0.0f, 0.0f)));
            VERIFY_IS_FALSE(xaml::SizeHelper::GetIsEmpty(MakeSize(0.0f, 9.0f)));
            VERIFY_IS_FALSE(xaml::SizeHelper::GetIsEmpty(MakeSize(3.0f, 4.0f)));
        });
    }

    void SizeHelperIntegrationTests::SizeHelperEqualsComparesFieldsAndTreatsEmptySizesAsEqual()
    {
        TestCleanupWrapper cleanup;

        RunOnUIThread([]()
        {
            auto a = MakeSize(3.0f, 4.0f);

            LOG_OUTPUT(L"Non-empty sizes compare width and height.");
            VERIFY_IS_TRUE(xaml::SizeHelper::Equals(a, MakeSize(3.0f, 4.0f)));
            VERIFY_IS_FALSE(xaml::SizeHelper::Equals(a, MakeSize(4.0f, 4.0f)));
            VERIFY_IS_FALSE(xaml::SizeHelper::Equals(a, MakeSize(3.0f, 3.0f)));
            VERIFY_IS_FALSE(xaml::SizeHelper::Equals(a, MakeSize(4.0f, 3.0f)));
            VERIFY_IS_TRUE(xaml::SizeHelper::Equals(MakeSize(0.0f, 0.0f), MakeSize(0.0f, 0.0f)));

            LOG_OUTPUT(L"Any two empty sizes are equal, whatever their negative values.");
            auto empty = xaml::SizeHelper::Empty;
            VERIFY_IS_TRUE(xaml::SizeHelper::Equals(empty, empty));
            VERIFY_IS_TRUE(xaml::SizeHelper::Equals(empty, MakeSize(-1.0f, 2.0f)));
            VERIFY_IS_TRUE(xaml::SizeHelper::Equals(MakeSize(2.0f, -3.0f), empty));

            LOG_OUTPUT(L"An empty size never equals a non-empty one, in either order.");
            VERIFY_IS_FALSE(xaml::SizeHelper::Equals(empty, MakeSize(0.0f, 0.0f)));
            VERIFY_IS_FALSE(xaml::SizeHelper::Equals(MakeSize(0.0f, 0.0f), empty));
            VERIFY_IS_FALSE(xaml::SizeHelper::Equals(MakeSize(-1.0f, 0.0f), MakeSize(0.0f, 0.0f)));
            VERIFY_IS_FALSE(xaml::SizeHelper::Equals(a, MakeSize(-3.0f, 4.0f)));
        });
    }

} } } } } }
