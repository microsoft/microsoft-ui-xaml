// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Reflection.PortableExecutable;

namespace WinUIProfiler.Engine.Symbols;

// Where the functions of an x64 or ARM64 binary are, from the function table Windows unwinds its stacks with.
internal static class ImageFunctions
{
    // Offsets in the image, in order: each function's first byte and the one after its last. Null when the file isn't the
    // image that was loaded (PeIdentity.Read), or has no such table.
    internal static (uint Start, uint End)[]? Read(string path, int expectedTimeDateStamp, int expectedSizeOfImage) =>
        PeIdentity.ReadImage(path, expectedTimeDateStamp, expectedSizeOfImage, reader =>
        {
            var arm64 = reader.PEHeaders.CoffHeader.Machine == Machine.Arm64;
            var table = reader.PEHeaders.PEHeader!.ExceptionTableDirectory;
            if (table.Size == 0 || !arm64 && reader.PEHeaders.CoffHeader.Machine != Machine.Amd64)
            {
                return null;
            }

            // An x64 entry has the function's start, its end and where its unwind data is; an ARM64 one its start and
            // unwind data, or where that is, with the function's length in instructions.
            var entry = reader.GetSectionData(table.RelativeVirtualAddress).GetReader(0, table.Size);
            var functions = new (uint Start, uint End)[table.Size / (arm64 ? 8 : 12)];
            for (var index = 0; index < functions.Length; index++)
            {
                var (start, end) = (entry.ReadUInt32(), entry.ReadUInt32());
                if (!arm64)
                {
                    entry.ReadUInt32();
                }
                else if ((end & 3) != 0)
                {
                    end = start + (end >> 2 & 0x7FF) * 4;
                }
                else
                {
                    end = start + (reader.GetSectionData((int)end).GetReader(0, 4).ReadUInt32() & 0x3FFFF) * 4;
                }

                functions[index] = (start, end);
            }

            return functions;
        });

    // The function with the offset, or null.
    internal static (uint Start, uint End)? At((uint Start, uint End)[] functions, ulong offset)
    {
        var (low, high) = (0, functions.Length);
        while (low < high)
        {
            var middle = (low + high) / 2;
            if (functions[middle].Start <= offset)
            {
                low = middle + 1;
            }
            else
            {
                high = middle;
            }
        }

        return low > 0 && offset < functions[low - 1].End ? functions[low - 1] : null;
    }
}
