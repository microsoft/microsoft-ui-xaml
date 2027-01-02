// Copyright (c) Microsoft Corporation.
// Licensed under the MIT License.
using System;
using System.Collections.Generic;
using System.Linq;
using System.Text;
using System.Threading.Tasks;

namespace LibManagedDll
{
    public class ForwardedType
    {
        public uint Test { get; set; }
    }
}

// LibManagedDll has public types with the same names. See TypeInfoSharingTests.
namespace TypeInfoGraph.Leaf
{
    internal static class LeafProperties
    {
        public static string GetText(object target) => null;
    }

    public static class LeafHelpers
    {
    }
}
