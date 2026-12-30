// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

namespace WinUIProfiler.Engine.Target;

// Hint only helps a person who uses this tool directly: a program that calls it has its own options, and may delete the log.
public sealed class PrivateRuntimeException(string reason, string hint) : InvalidOperationException($"{reason} {hint}")
{
    internal const string RuntimeSourceHint = "With --runtime-source, you can name the folder of the complete runtime that the " +
        "app normally uses.";

    public string Reason => reason;
}
