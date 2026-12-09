// Copyright (c) Microsoft Corporation.
// Licensed under the MIT License. See LICENSE in the project root for license information.

namespace Microsoft.UI.Xaml.Markup.Compiler.Utilities
{
    /// <summary>
    /// Well-known public key tokens for assemblies from the .NET BCL.
    /// </summary>
    internal static class WellKnownPublicKeyTokens
    {
        /// <summary>
        /// The public key token for <c>mscorlib</c> (<c>b77a5c561934e089</c>).
        /// </summary>
        public static readonly byte[] MSCorLib = { 0xB7, 0x7A, 0x5C, 0x56, 0x19, 0x34, 0xE0, 0x89 };

        /// <summary>
        /// The public key token for <c>System.Runtime.dll</c> and most other BCL assemblies (<c>b03f5f7f11d50a3a</c>).
        /// </summary>
        public static readonly byte[] SystemRuntime = { 0xB0, 0x3F, 0x5F, 0x7F, 0x11, 0xD5, 0x0A, 0x3A };

        /// <summary>
        /// The public key token for <c>System.Memory.dll</c> and other BCL assemblies shipped as packages (<c>cc7b13ffcd2ddd51</c>).
        /// </summary>
        public static readonly byte[] SystemMemory = { 0xCC, 0x7B, 0x13, 0xFF, 0xCD, 0x2D, 0xDD, 0x51 };

        /// <summary>
        /// The public key token for <c>System.Private.CoreLib.dll</c> (<c>7cec85d7bea7798e</c>).
        /// </summary>
        public static readonly byte[] SystemPrivateCoreLib = { 0x7C, 0xEC, 0x85, 0xD7, 0xBE, 0xA7, 0x79, 0x8E };

        /// <summary>
        /// The public key token for <c>WindowsBase.dll</c> (<c>31bf3856ad364e35</c>).
        /// </summary>
        public static readonly byte[] WindowsBase = { 0x31, 0xBF, 0x38, 0x56, 0xAD, 0x36, 0x4E, 0x35 };
    }
}
