// Copyright (c) Microsoft Corporation.
// Licensed under the MIT License.
using System;
using System.CodeDom.Compiler;
using Microsoft.UI.Xaml.Markup;

// The XAML metadata providers and types of a small graph of libraries. The tests only use the metadata of these classes, to
// generate type info that references them. See TypeInfoSharingTests.
namespace TypeInfoGraph
{
    public class ProviderBase : IXamlMetadataProvider
    {
        public IXamlType GetXamlType(Type type) => null;

        public IXamlType GetXamlType(string fullName) => null;

        public XmlnsDefinition[] GetXmlnsDefinitions() => null;
    }

    public sealed class HandwrittenProvider : ProviderBase
    {
    }
}

namespace TypeInfoGraph.Leaf
{
    public enum LeafKind
    {
        Default,
    }

    public class LeafType
    {
        public string Text { get; set; }

        public LeafKind Kind { get; set; }
    }

    // LibManagedDllSatellite has types with the same names as these two.
    public static class LeafProperties
    {
        public static string GetText(object target) => null;
    }

    public static class LeafHelpers
    {
    }

    namespace Leaf_XamlTypeInfo
    {
        [GeneratedCode("Microsoft.UI.Xaml.Markup.Compiler", " 1.0.0.0")]
        public sealed class XamlMetaDataProvider : ProviderBase
        {
        }
    }
}

namespace TypeInfoGraph.MidA
{
    public class MidAType : Leaf.LeafType
    {
    }

    namespace MidA_XamlTypeInfo
    {
        [GeneratedCode("Microsoft.UI.Xaml.Markup.Compiler", " 1.0.0.0")]
        public sealed class XamlMetaDataProvider : ProviderBase
        {
            // Only this one looks like it was built with EnableOptimizedXamlTypeInfo.
            private static readonly object _provider = new object();
        }
    }
}

namespace TypeInfoGraph.MidB
{
    public class MidBType
    {
    }

    namespace MidB_XamlTypeInfo
    {
        [GeneratedCode("Microsoft.UI.Xaml.Markup.Compiler", " 1.0.0.0")]
        public sealed class XamlMetaDataProvider : ProviderBase
        {
        }
    }
}

namespace TypeInfoGraph.Top
{
    public class TopType
    {
    }

    namespace Top_XamlTypeInfo
    {
        [GeneratedCode("Microsoft.UI.Xaml.Markup.Compiler", " 1.0.0.0")]
        public sealed class XamlMetaDataProvider : ProviderBase
        {
        }
    }
}

namespace TypeInfoGraph.App
{
    public class AppType
    {
    }
}

// The standard name of System.UInt16 is also "UInt16".
public class UInt16
{
}
