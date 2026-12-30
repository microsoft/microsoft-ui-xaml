// Copyright (c) Microsoft Corporation.
// Licensed under the MIT License.

namespace EnumLibCS
{
    public enum IntEnum { Zero, One, Two, Four = 4 }
    public enum SByteEnum : sbyte { NegativeOne = -1, One = 1 }
    public enum LongEnum : long { Big = 0x100000000 }
    public enum ULongEnum : ulong { Three = 3, Max = 0xFFFFFFFFFFFFFFFF }

    [System.Flags]
    public enum ByteEnum : byte { One = 1, Four = 4 }

    [System.Flags]
    public enum ShortEnum : short { One = 1, Four = 4 }

    [System.Flags]
    public enum UShortEnum : ushort { One = 1, Four = 4 }

    [System.Flags]
    public enum UIntEnum : uint { One = 1, Four = 4 }

    public enum ContentAlignment { Right, Left, Vertical }

    public class EnumHolder
    {
        // Like ButtonBase.CommandParameter (GH #7633) and the component property in GH #11885.
        public object Content { get; set; }

        public IntEnum Int { get; set; }
        public IntEnum? NullableInt { get; set; }
        public SByteEnum SByte { get; set; }
        public LongEnum Long { get; set; }
        public ULongEnum ULong { get; set; }
        public ByteEnum Byte { get; set; }
        public ShortEnum Short { get; set; }
        public UShortEnum UShort { get; set; }
        public UIntEnum UInt { get; set; }
    }
}
