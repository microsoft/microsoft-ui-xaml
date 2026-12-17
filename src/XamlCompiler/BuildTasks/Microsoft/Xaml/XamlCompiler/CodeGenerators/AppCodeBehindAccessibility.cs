// Copyright (c) Microsoft Corporation.
// Licensed under the MIT License. See LICENSE in the project root for license information.

using System;
using System.IO;
using System.Text;
using System.Text.RegularExpressions;

namespace Microsoft.UI.Xaml.Markup.Compiler.CodeGen
{
    /// <summary>
    /// Decides whether the generated App partial in XamlTypeInfo.g.cs/.vb may declare 'public'.
    /// The generated partial historically declares 'public', which makes an App declared without a modifier public.
    /// That default is kept; only an App that explicitly declares 'internal' (C#) or 'Friend' (VB) in its code-behind
    /// gets a generated partial without an accessibility modifier, so the two declarations don't conflict (CS0262).
    /// Compiled metadata can't tell 'partial class App' and 'internal partial class App' apart, so the code-behind
    /// source is read.
    /// </summary>
    internal static class AppCodeBehindAccessibility
    {
        /// <summary>
        /// Reads the code-behind next to the App XAML file (for example App.xaml.cs) and returns true when it declares
        /// the App class with an explicit non-public accessibility. Returns false when the file can't be read.
        /// </summary>
        internal static bool CodeBehindDeclaresNonPublicApp(string appXamlFullPath, string languageSourceExtension, string appShortName, bool isVisualBasic)
        {
            if (string.IsNullOrEmpty(appXamlFullPath) || string.IsNullOrEmpty(languageSourceExtension) || string.IsNullOrEmpty(appShortName))
            {
                return false;
            }

            string codeBehindPath = appXamlFullPath + languageSourceExtension;
            try
            {
                if (!File.Exists(codeBehindPath))
                {
                    return false;
                }
                return DeclaresNonPublicApp(File.ReadAllText(codeBehindPath), appShortName, isVisualBasic);
            }
            catch (Exception e) when (e is IOException || e is UnauthorizedAccessException || e is NotSupportedException || e is ArgumentException)
            {
                return false;
            }
        }

        /// <summary>
        /// Returns true when every declaration of the class 'appShortName' in the source says 'internal' (C#) or
        /// 'Friend' (VB). Any declaration without that modifier keeps the default 'public', because the compiler can't
        /// tell which '#if' branch is active or which modifier wins.
        /// </summary>
        internal static bool DeclaresNonPublicApp(string source, string appShortName, bool isVisualBasic)
        {
            if (string.IsNullOrEmpty(source) || string.IsNullOrEmpty(appShortName))
            {
                return false;
            }

            string code = StripPreprocessorDirectiveLines(isVisualBasic ? StripVisualBasicCommentsAndStrings(source) : StripCSharpCommentsAndLiterals(source));
            if (!isVisualBasic && code.IndexOf('\\') >= 0)
            {
                // A Unicode escape outside literals (for example 'class \u0041pp') could hide a declaration.
                return false;
            }
            string modifiers = isVisualBasic
                ? @"(?:public|friend|partial|notinheritable|mustinherit|shadows|private|protected)"
                : @"(?:public|internal|partial|sealed|abstract|static|unsafe|new|private|protected|file)";
            var declaration = new Regex(
                @"(?<![\w@])(?<mods>(?:" + modifiers + @"\s+)*)class\s+@?" + Regex.Escape(appShortName) + @"(?![\w])",
                isVisualBasic ? RegexOptions.IgnoreCase | RegexOptions.CultureInvariant : RegexOptions.CultureInvariant);

            var options = isVisualBasic ? RegexOptions.IgnoreCase | RegexOptions.CultureInvariant : RegexOptions.CultureInvariant;
            bool found = false;
            foreach (Match match in declaration.Matches(code))
            {
                string mods = match.Groups["mods"].Value;
                if (!Regex.IsMatch(mods, isVisualBasic ? @"\bfriend\b" : @"\binternal\b", options) ||
                    Regex.IsMatch(mods, @"\bpublic\b", options))
                {
                    return false;
                }
                found = true;
            }
            return found;
        }

        /// <summary>
        /// Finds the App partial that a previous pass 2 wrote into XamlTypeInfo.g.cs/.vb and reports whether it
        /// declared 'public'. Returns false when the file has no App partial.
        /// </summary>
        internal static bool TryReadGeneratedAppDeclaration(string xamlTypeInfoContents, bool isVisualBasic, out string appShortName, out bool declaresPublic)
        {
            appShortName = null;
            declaresPublic = false;
            if (string.IsNullOrEmpty(xamlTypeInfoContents))
            {
                return false;
            }

            Match match = isVisualBasic
                ? Regex.Match(xamlTypeInfoContents, @"^[ \t]*Partial (?<public>Public )?Class (?<name>\w+)[ \t]*\r?\n[ \t]*Implements \S*IXamlMetadataProvider\b", RegexOptions.Multiline | RegexOptions.CultureInvariant)
                : Regex.Match(xamlTypeInfoContents, @"^[ \t]*(?<public>public )?partial class (?<name>\w+) : \S*IXamlMetadataProvider\b", RegexOptions.Multiline | RegexOptions.CultureInvariant);
            if (!match.Success)
            {
                return false;
            }

            appShortName = match.Groups["name"].Value;
            declaresPublic = match.Groups["public"].Success;
            return true;
        }

        // Replaces comments and string/character literals with spaces so that text inside them isn't read as code.
        private static string StripCSharpCommentsAndLiterals(string source)
        {
            var result = new StringBuilder(source.Length);
            int i = 0;
            while (i < source.Length)
            {
                char c = source[i];
                char next = i + 1 < source.Length ? source[i + 1] : '\0';
                if (c == '/' && next == '/')
                {
                    while (i < source.Length && source[i] != '\n')
                    {
                        result.Append(' ');
                        i++;
                    }
                }
                else if (c == '/' && next == '*')
                {
                    int end = source.IndexOf("*/", i + 2, StringComparison.Ordinal);
                    end = end < 0 ? source.Length : end + 2;
                    Blank(source, result, i, end);
                    i = end;
                }
                else if (c == '"' || c == '\'' || ((c == '@' || c == '$') && IsStringStart(source, i)))
                {
                    int end = SkipCSharpLiteral(source, i);
                    Blank(source, result, i, end);
                    i = end;
                }
                else
                {
                    result.Append(c);
                    i++;
                }
            }
            return result.ToString();
        }

        // Replaces '#if', '#region' and other directive lines with ';' so that their text isn't read as a modifier and a
        // modifier on one side of a directive isn't joined to a declaration on the other side. The code between stays.
        private static string StripPreprocessorDirectiveLines(string code)
        {
            return Regex.Replace(code, @"^[ \t]*#[^\r\n]*", match => ";" + new string(' ', match.Length - 1), RegexOptions.Multiline | RegexOptions.CultureInvariant);
        }

        private static bool IsStringStart(string source, int i)
        {
            int j = i;
            while (j < source.Length && (source[j] == '@' || source[j] == '$'))
            {
                j++;
            }
            return j < source.Length && source[j] == '"';
        }

        private static int SkipCSharpLiteral(string source, int start)
        {
            int i = start;
            bool verbatim = false;
            bool interpolated = false;
            while (source[i] == '@' || source[i] == '$')
            {
                verbatim |= source[i] == '@';
                interpolated |= source[i] == '$';
                i++;
            }

            char quote = source[i];
            if (quote == '"' && !verbatim)
            {
                int quoteCount = 0;
                while (i < source.Length && source[i] == '"')
                {
                    quoteCount++;
                    i++;
                }
                if (quoteCount >= 3)
                {
                    // Raw string literal: ends at the same number of quotes.
                    int end = source.IndexOf(new string('"', quoteCount), i, StringComparison.Ordinal);
                    return end < 0 ? source.Length : end + quoteCount;
                }
                if (quoteCount == 2)
                {
                    // Empty string "".
                    return i;
                }
            }
            else
            {
                i++;
            }

            int holeDepth = 0;
            while (i < source.Length)
            {
                char c = source[i];
                if (interpolated && c == '{')
                {
                    if (holeDepth == 0 && i + 1 < source.Length && source[i + 1] == '{')
                    {
                        i += 2;
                        continue;
                    }
                    holeDepth++;
                    i++;
                    continue;
                }
                if (holeDepth > 0)
                {
                    // Inside an interpolation hole: nested literals are skipped as a whole.
                    if (c == '}')
                    {
                        holeDepth--;
                        i++;
                    }
                    else if (c == '"' || c == '\'' || ((c == '@' || c == '$') && IsStringStart(source, i)))
                    {
                        i = SkipCSharpLiteral(source, i);
                    }
                    else
                    {
                        i++;
                    }
                    continue;
                }
                if (!verbatim && c == '\\')
                {
                    i += 2;
                    continue;
                }
                if (c == quote)
                {
                    if (verbatim && i + 1 < source.Length && source[i + 1] == quote)
                    {
                        i += 2;
                        continue;
                    }
                    return i + 1;
                }
                if (!verbatim && c == '\n')
                {
                    return i;
                }
                i++;
            }
            return source.Length;
        }

        private static string StripVisualBasicCommentsAndStrings(string source)
        {
            var result = new StringBuilder(source.Length);
            int i = 0;
            while (i < source.Length)
            {
                char c = source[i];
                if (c == '"')
                {
                    int end = i + 1;
                    while (end < source.Length)
                    {
                        if (source[end] == '"')
                        {
                            if (end + 1 < source.Length && source[end + 1] == '"')
                            {
                                end += 2;
                                continue;
                            }
                            end++;
                            break;
                        }
                        if (source[end] == '\n')
                        {
                            break;
                        }
                        end++;
                    }
                    Blank(source, result, i, end);
                    i = end;
                }
                else if (c == '\'' || IsRemComment(source, i))
                {
                    while (i < source.Length && source[i] != '\n')
                    {
                        result.Append(' ');
                        i++;
                    }
                }
                else
                {
                    result.Append(c);
                    i++;
                }
            }
            return result.ToString();
        }

        private static bool IsRemComment(string source, int i)
        {
            if (i + 3 > source.Length || string.Compare(source, i, "REM", 0, 3, StringComparison.OrdinalIgnoreCase) != 0)
            {
                return false;
            }
            bool startsWord = i == 0 || !char.IsLetterOrDigit(source[i - 1]) && source[i - 1] != '_';
            bool endsWord = i + 3 == source.Length || char.IsWhiteSpace(source[i + 3]);
            return startsWord && endsWord;
        }

        private static void Blank(string source, StringBuilder result, int start, int end)
        {
            for (int i = start; i < end; i++)
            {
                result.Append(source[i] == '\n' ? '\n' : ' ');
            }
        }
    }
}
