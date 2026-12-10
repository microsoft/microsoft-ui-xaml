// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <WexTestClass.h>

namespace Windows { namespace UI { namespace Xaml { namespace Tests { namespace Base {

class AllocationUnitTests
{
public:
    BEGIN_TEST_CLASS(AllocationUnitTests)
    END_TEST_CLASS()

    TEST_METHOD(ConcurrentAllocationsWithoutExplicitLockInit);
};

} } } } }
