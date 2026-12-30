// Copyright (c) Microsoft Corporation. All rights reserved.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System.Globalization;
using System.Text;

namespace WinUIProfiler.Engine.Symbols;

// Names of C# functions as Namespace.Type.Method, without the parameters, so a method's overloads have one name. The .NET
// runtime writes a type as reflection does, and so do the native PDBs of precompiled code. Here generic and nested types read
// as in C#: System.Collections.Generic.Dictionary`2+KeyCollection[System.Int32,App.Row] is
// System.Collections.Generic.Dictionary<System.Int32, App.Row>.KeyCollection.
internal static class ManagedNames
{
    // A type with type arguments nested deeper than this keeps the runtime's name.
    private const int MaxDepth = 64;

    // From the type and the method of a runtime event. The type is empty for a method outside a type.
    internal static string Function(string type, string method) => type.Length == 0 ? method : $"{TypeName(type)}.{method}";

    // From the symbol of a precompiled method, which has its whole signature, such as
    // System.Boolean System.Collections.Generic.HashSet`1[System.__Canon]::Add(System.__Canon). Others stay as they are.
    internal static string FromSymbol(string symbol)
    {
        var separator = symbol.IndexOf("::", StringComparison.Ordinal);
        if (separator < 0)
        {
            return symbol;
        }

        // The type follows the return type, after the last space outside brackets.
        var start = separator;
        for (var depth = 0; start > 0 && (depth != 0 || symbol[start - 1] != ' '); start--)
        {
            depth += symbol[start - 1] is ']' or '>' or ')' ? 1 : symbol[start - 1] is '[' or '<' or '(' ? -1 : 0;
        }

        // The method ends at its type arguments or parameters. An explicitly implemented one has its interface's in <>.
        var method = separator + 2;
        var end = method;
        for (var depth = 0; end < symbol.Length && (depth != 0 || symbol[end] is not ('[' or '(')); end++)
        {
            depth += symbol[end] is '<' ? 1 : symbol[end] is '>' ? -1 : 0;
        }

        return Function(symbol[start..separator], symbol[method..end]);
    }

    // The type's name in its assembly's metadata, with a + before that of a nested one: without type arguments and escapes.
    internal static string WithoutArguments(string type)
    {
        var name = new StringBuilder(type.Length);
        var depth = 0;
        for (var position = 0; position < type.Length && (depth != 0 || type[position] != '['); position++)
        {
            if (type[position] == '\\' && position + 1 < type.Length)
            {
                position++;
            }
            else
            {
                depth += type[position] == '<' ? 1 : type[position] == '>' ? -1 : 0;
            }

            name.Append(type[position]);
        }

        return name.ToString();
    }

    private static string TypeName(string type)
    {
        if (type.IndexOfAny(['`', '+', '[', '\\']) < 0)
        {
            return type;
        }

        var name = new StringBuilder(type.Length);
        var position = 0;
        return AppendType(type, ref position, name, 0) && position == type.Length ? name.ToString() : type.Replace('+', '.');
    }

    // Reads the type at the position, and moves behind it. False when it has a form that isn't known here.
    private static bool AppendType(string text, ref int position, StringBuilder output, int depth)
    {
        if (depth > MaxDepth)
        {
            return false;
        }

        // The type and those it's nested in, outermost first, each with how many type parameters it declares.
        var levels = new List<(string Name, int Arity)>();
        do
        {
            var name = ReadName(text, ref position);
            var arity = 0;
            if (Skip(text, ref position, '`') && !ReadNumber(text, ref position, out arity) || name.Length == 0)
            {
                return false;
            }

            levels.Add((name, arity));
        }
        while (Skip(text, ref position, '+'));

        // The type arguments of all of them follow the innermost. Brackets that are empty or have a comma are an array's.
        var arguments = new List<string>();
        if (position + 1 < text.Length && text[position] == '[' && text[position + 1] is not (']' or ',' or '*'))
        {
            position++;
            do
            {
                while (Skip(text, ref position, ' '))
                {
                }

                var argument = new StringBuilder();
                if (!AppendType(text, ref position, argument, depth + 1))
                {
                    return false;
                }

                arguments.Add(argument.ToString());
            }
            while (Skip(text, ref position, ','));
            if (!Skip(text, ref position, ']') || arguments.Count != levels.Sum(level => level.Arity))
            {
                return false;
            }
        }

        var used = 0;
        for (var level = 0; level < levels.Count; level++)
        {
            var (name, arity) = levels[level];
            output.Append(level == 0 ? "" : ".").Append(name);
            if (arity > 0 && arguments.Count == 0)
            {
                output.Append(CultureInfo.InvariantCulture, $"`{arity}");
            }
            else if (arity > 0)
            {
                output.Append('<').AppendJoin(", ", arguments.GetRange(used, arity)).Append('>');
                used += arity;
            }
        }

        // What makes it an array, a pointer or a reference.
        while (position < text.Length && text[position] is '[' or '*' or '&')
        {
            var end = position + 1;
            if (text[position] == '[')
            {
                while (end < text.Length && text[end] is ',' or '*')
                {
                    end++;
                }

                if (end == text.Length || text[end++] != ']')
                {
                    return false;
                }
            }

            output.Append(text, position, end - position);
            position = end;
        }

        return true;
    }

    // A backslash precedes a character that would end the name. The compiler's own names have any inside <>, as that of an
    // iterator: <System-Collections-Generic-IEnumerable<System-Collections-Generic-KeyValuePair<TKey,TValue>>-GetEnumerator>d__3.
    private static string ReadName(string text, ref int position)
    {
        var name = new StringBuilder();
        for (var depth = 0; position < text.Length; position++)
        {
            var character = text[position];
            if (character == '\\' && position + 1 < text.Length)
            {
                name.Append(text[++position]);
                continue;
            }

            if (depth == 0 && character is '`' or '+' or '[' or ']' or ',' or '*' or '&')
            {
                break;
            }

            depth += character == '<' ? 1 : character == '>' ? -1 : 0;
            name.Append(character);
        }

        return name.ToString();
    }

    private static bool ReadNumber(string text, ref int position, out int number)
    {
        var start = position;
        while (position < text.Length && char.IsAsciiDigit(text[position]))
        {
            position++;
        }

        return int.TryParse(text.AsSpan(start, position - start), NumberStyles.None, CultureInfo.InvariantCulture, out number);
    }

    private static bool Skip(string text, ref int position, char character)
    {
        if (position == text.Length || text[position] != character)
        {
            return false;
        }

        position++;
        return true;
    }
}
