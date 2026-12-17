// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

#pragma once

#include <CDependencyObject.h>

namespace PropertyValueHelpers
{
    // Native layout getters need a struct copy, not an owning CValue. Copy it before
    // returning so no address into the sparse table survives a property mutation.
    template <ValueType valueType>
    typename CValueDetails::ValueTypeInfo<valueType>::Type GetStructValueByIndex(
        const CDependencyObject& object,
        KnownPropertyIndex index)
    {
        static_assert(valueType == valueThickness || valueType == valueCornerRadius);

        const auto& table = object.GetValueTable();
        if (table)
        {
            const auto it = table->find(index);
            if (it != table->end() && it->second.value.GetType() == valueType)
            {
                const auto& value = it->second.value;
                return *value.As<valueType>();
            }
        }

        CValue value;
        VERIFYHR(object.GetValueByIndex(index, &value));
        return *value.As<valueType>();
    }
}
