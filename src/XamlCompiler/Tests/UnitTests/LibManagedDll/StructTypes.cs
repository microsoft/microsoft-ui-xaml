// Copyright (c) Microsoft Corporation.
// Licensed under the MIT License.

namespace LibManagedDll
{
    public struct BindStructInner
    {
        public string Value;
    }

    public struct BindStruct
    {
        public string Name;
        public bool Enabled;
        public BindStructInner Inner;
    }

    public class BindStructHolder
    {
        public BindStruct Item { get; set; }
    }
}
