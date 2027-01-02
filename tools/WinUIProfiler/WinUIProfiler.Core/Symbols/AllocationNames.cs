// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Text.RegularExpressions;

namespace WinUIProfiler.Engine.Symbols;

// What an allocation is called and the call that says so. IsType is false when only the function that made it is known;
// IsHelper is true when that function is only a memory helper, so more callers could give a better name.
internal sealed record AllocationName(string Text, bool IsType, CodeSite Site, bool IsHelper = false);

// Chooses the name of an allocation from the code that made it, innermost call first.
internal static partial class AllocationNames
{
    // The first call that names a type or a function other than a memory helper decides. Null without any function name.
    internal static AllocationName? Choose(IEnumerable<CodeSite> calls)
    {
        AllocationName? helper = null;
        foreach (var call in calls)
        {
            if (call.Function is null)
            {
                break; // its callers would name the wrong code
            }

            string[] functions = [.. call.Inlined ?? [], call.Function];
            foreach (var function in functions)
            {
                if (AllocatedType(function) is { } type)
                {
                    return new(type, true, call);
                }

                if (!IsHelper(function))
                {
                    break;
                }
            }

            if (call.Type is { } recorded && !IsPlain(recorded))
            {
                return new(recorded, true, call);
            }

            if (functions.FirstOrDefault(function => !IsHelper(function)) is { } first)
            {
                return first.EndsWith("::Create", StringComparison.Ordinal) ? new(first[..^"::Create".Length], true, call) : new(first, false, call);
            }

            helper ??= new(functions[^1], false, call, true);
        }

        return helper;
    }

    // The type that a function allocates according to its own name. Null if it doesn't say, or for plain data.
    internal static string? AllocatedType(string function)
    {
        const string OperatorNew = "::operator new";
        if (function.IndexOf(OperatorNew, StringComparison.Ordinal) is > 0 and var end && end + OperatorNew.Length + 2 >= function.Length)
        {
            return Clean(function[..end]);
        }

        foreach (Match match in Makers().Matches(function))
        {
            if (Argument(function, match.Index + match.Length) is { } type)
            {
                return Clean(type);
            }
        }

        return null;
    }

    private static string? Clean(string type)
    {
        type = type.Trim();
        foreach (var prefix in new[] { "class ", "struct ", "enum ", "const " })
        {
            if (type.StartsWith(prefix, StringComparison.Ordinal))
            {
                type = type[prefix.Length..];
            }
        }

        return IsPlain(type) || type.StartsWith("std::", StringComparison.Ordinal) && !type.Contains("_node<", StringComparison.Ordinal) ? null : type;
    }

    // Data whose type says nothing about its purpose.
    private static bool IsPlain(string type) => Plain().IsMatch(type);

    // The first template argument; start is just after the opening bracket.
    private static string? Argument(string text, int start)
    {
        var depth = 0;
        for (var i = start; i < text.Length; i++)
        {
            switch (text[i])
            {
                case '<' or '(':
                    depth++;
                    break;
                case ',' when depth == 0:
                case '>' when depth == 0:
                    return i == start ? null : text[start..i];
                case '>' or ')':
                    depth--;
                    break;
            }
        }

        return null;
    }

    private static bool IsHelper(string function) => Helpers().IsMatch(function);

    [GeneratedRegex(@"(?:\b(?:Make|MakeAllocator|MakeAndInitialize|make|make_self|make_unique|make_unique_nothrow|make_shared|make_unique_failfast|make_shared_nothrow)|" +
        @"\bComObject|\bCreateComObjectInstance(?:NoInit)?|\bstack_allocator|\b_xvector_base|^std::allocator)<")]
    private static partial Regex Makers();

    [GeneratedRegex(@"^(?:const )?(?:(?:unsigned|signed) )?(?:void|bool|char|char8_t|char16_t|char32_t|wchar_t|short|int|long|long long|__int64|float|double|BYTE|byte)(?: const)?(?: ?\[\d*\])*(?: ?\*)*$")]
    private static partial Regex Plain();

    [GeneratedRegex(@"^(?:std|wil|ctl|winrt::impl|Microsoft::WRL|ATL|containers|Jupiter::arena|gsl|details)::|^(?:winrt::(?:make|hstring|com_array))|(?:^|::)(?:make_xref|MakeCallback|MakeAgileCallback|ensure_control_block)(?:<.*>)?$|^Jupiter::stack_|" +
        @"^_?(?:xvector|xstring|xstack|xmap|xchainedmap|xrefcount)\w*[<:]|operator new|" +
        @"(?:^|::)(?:_?[a-z]*_?(?:malloc|calloc|realloc)(?:_\w+)?|_?wcsdup|_?strdup|\w*(?:Alloc|Allocate|ReAlloc|ReAllocate|HeapAlloc|AllocHelper)(?:Clear|Raw|Impl|Memory|Array|Inner|Bytes|Ex|Failfast|FailFast)?|allocate)(?:<.*>)?$",
        RegexOptions.CultureInvariant)]
    private static partial Regex Helpers();
}
