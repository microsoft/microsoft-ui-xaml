// Copyright (c) Microsoft Corporation.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.ComponentModel;

// The type converters that BuiltInValueConverter associates with built-in types, whose System.Xaml implementations depend on
// the object writer runtime (XamlRuntime, SafeReflectionInvoker, value serializers) that isn't Native AOT compatible. The XAML
// compiler never converts values with them: it only needs to know that a type has a converter (XamlType.TypeConverter,
// XamlValueConverter.ConverterType), so they have no conversion logic. Their names and visibilities are the ones of System.Xaml,
// which XamlValueConverter exposes through Name and IsPublic.

namespace System.Xaml
{
    internal class EventConverter : TypeConverter
    {
    }
}

namespace System.Xaml.Replacements
{
    internal class DateTimeConverter2 : TypeConverter
    {
    }
}