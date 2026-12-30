# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License. See LICENSE in the project root for license information.

[CmdletBinding()]
param(
    [string]$ProjectionDirectory,
    [string]$SdkWinRTDirectory,
    [string]$OverlayDirectory,
    [string[]]$SourceFiles,
    [string]$TelemetryHeader = 'MuxcTraceLogging.h',
    [string]$ReportPath,
    [switch]$AuditOnly
)

$ErrorActionPreference = 'Stop'

Add-Type -TypeDefinition @'
using System;
using System.Collections.Generic;
using System.Linq;
using System.Text.RegularExpressions;

public sealed class WinUIAbiEdit
{
    public string Text;
    public int Added;
    public int Existing;
    public int Removed;
    public int Adapted;
}

public static class WinUIAbiInstrumenter
{
    public static readonly HashSet<string> StaticMethods = new HashSet<string>();
    static readonly Dictionary<string, HashSet<string>> Bases = new Dictionary<string, HashSet<string>>();
    static readonly Regex Tokens = new Regex(
        @"(?:u8|u|U|L)?R""(?<d>[^ ()\\\t\r\n]{0,16})\([\s\S]*?\)\k<d>""|//[^\r\n]*|/\*[\s\S]*?\*/|""(?:\\[\s\S]|[^""\\])*""|'(?:\\[\s\S]|[^'\\])*'|^[ \t]*#(?:[^\r\n]*\\\r?\n)*[^\r\n]*",
        RegexOptions.Multiline);
    static readonly Regex Signatures = new Regex(
        @"\b(?:(?<macro>IFACEMETHODIMP|STDMETHODIMP)(?:_\(\s*(?<type>[^)]+)\s*\))?\s+(?:STDMETHODCALLTYPE\s+)?(?<name>(?:\w+::)*\w+(?:##\w+)*)\s*\(|(?:IFACEMETHOD|STDMETHOD)(?:_\(\s*(?<type>[^,]+),\s*(?<name>\w+(?:##\w+)*)\s*\)|\(\s*(?<name>\w+(?:##\w+)*)\s*\))\s*\(|(?<type>HRESULT|ULONG|UINT|DWORD|int32_t|uint32_t|long)\s+(?:STDMETHODCALLTYPE|__stdcall)\s+(?<name>(?:\w+::)*\w+(?:##\w+)*)\s*\()",
        RegexOptions.Compiled, TimeSpan.FromSeconds(5));
    static readonly Regex Tail = new Regex(
        @"\G\s*(?:(?:const|volatile|override|final|noexcept(?:\s*\([^)]*\))?|throw\s*\([^)]*\))\s*)*(?<try>try\s*)?\{");
    static readonly Regex Classes = new Regex(@"(?:\b(?:class|struct)\s+(?:(?:__declspec|DECLSPEC_UUID)\s*\([^;{}]*?\)\s*)*(?<name>\w+)\b|\bPARTIAL_CLASS\(\s*(?<name>\w+)\s*\))(?=[^;{}]*(?<open>\{))");

    static Tuple<int, int, string> Owner(Tuple<int, int, string>[] classes, int position)
    {
        int low = 0, high = classes.Length - 1;
        while (low <= high)
        {
            int middle = low + (high - low) / 2;
            if (classes[middle].Item1 < position) low = middle + 1;
            else high = middle - 1;
        }
        for (int i = high; i >= 0; --i)
            if (position < classes[i].Item2) return classes[i];
        return null;
    }

    public static void RegisterStaticMethods(string source)
    {
        string mask = Tokens.Replace(source, m => new string(' ', m.Length));
        var classes = Classes.Matches(mask).Cast<Match>()
            .Select(m => Tuple.Create(m.Index, Close(mask, m.Groups["open"].Index, '{', '}'), m.Groups["name"].Value)).ToArray();
        foreach (Match definition in Classes.Matches(mask))
        {
            string name = definition.Groups["name"].Value;
            string parent = null;
            if (definition.Value.StartsWith("PARTIAL_CLASS")) parent = name + "Generated";
            else
            {
                int from = definition.Groups["name"].Index + definition.Groups["name"].Length;
                string inheritance = mask.Substring(from, definition.Groups["open"].Index - from);
                Match colon = Regex.Match(inheritance, @"(?<!:):(?!:)");
                if (colon.Success)
                {
                    inheritance = inheritance.Substring(colon.Index + 1);
                    int depth = 0, end = inheritance.Length;
                    for (int i = 0; i < inheritance.Length; ++i)
                    {
                        if (inheritance[i] == '<') ++depth;
                        if (inheritance[i] == '>') --depth;
                        if (inheritance[i] == ',' && depth == 0) { end = i; break; }
                    }
                    parent = Regex.Replace(Regex.Replace(inheritance.Substring(0, end),
                        @"\b(public|private|protected|virtual)\b", ""), @"\s+", " ").Trim();
                }
            }
            if (!String.IsNullOrEmpty(parent))
            {
                HashSet<string> values;
                if (!Bases.TryGetValue(name, out values)) Bases.Add(name, values = new HashSet<string>());
                values.Add(parent);
            }
        }
        foreach (Match method in Regex.Matches(mask, @"\bstatic\s+(?:_Check_return_\s+)?(?:HRESULT|long|int32_t|uint32_t|STDMETHODIMP(?:_\([^)]*\))?)\s+(?:(?:STDMETHODCALLTYPE|__stdcall)\s+)?(\w+)\s*\("))
        {
            var owner = Owner(classes, method.Index);
            if (owner != null) StaticMethods.Add(owner.Item3 + "::" + method.Groups[1].Value);
        }
    }

    static string AdaptSuper(string original, string mask, string owner)
    {
        var calls = Regex.Matches(mask, @"\b__super\s*::");
        HashSet<string> parents;
        if (!Bases.TryGetValue(owner, out parents) || parents.Count != 1)
        {
            if (calls.Count == 0) return original;
            throw new InvalidOperationException("Resolve the explicit base type for __super calls in " + owner);
        }
        string parentType = parents.Single();
        if (calls.Count == 0) calls = Regex.Matches(mask, Regex.Escape(parentType) + "::");
        if (calls.Count == 0) return original;
        // The injected base-class name preserves the specialization and avoids commas in IFC macros.
        Match name = Regex.Match(parentType, @"^(?:\w+::)*(?<name>\w+)(?:\s*<[\s\S]*>|)$");
        if (!name.Success) throw new InvalidOperationException("Resolve the injected base-class name for " + owner);
        string parent = name.Groups["name"].Value + "::";
        foreach (Match call in calls.Cast<Match>().Reverse())
            original = original.Remove(call.Index, call.Length).Insert(call.Index, parent);
        return original;
    }

    static int Close(string text, int open, char left, char right)
    {
        int depth = 1;
        for (int i = open + 1; i < text.Length; ++i)
        {
            if (text[i] == left) ++depth;
            else if (text[i] == right && --depth == 0) return i;
        }
        throw new InvalidOperationException("Unbalanced ABI declaration or body at offset " + open);
    }

    static string DirectBody(string original, string mask, string type, bool functionTry, string newline)
    {
        string body = functionTry ? original : original.Substring(1, original.Length - 2);
        string bodyMask = functionTry ? mask : mask.Substring(1, mask.Length - 2);
        string scopeName = "winuiAbiTraceScope", resultName = "winuiAbiTraceResult";
        while (body.Contains(scopeName)) scopeName += "_";
        while (body.Contains(resultName)) resultName += "_";
        var nested = new List<Tuple<int, int>>();
        foreach (Match lambda in Regex.Matches(bodyMask,
            @"\[[^\]]*\]\s*(?:\([^)]*\))?\s*(?:mutable\s*)?(?:noexcept(?:\s*\([^)]*\))?\s*)?(?:->[^{}]+)?\{"))
        {
            int open = lambda.Index + lambda.Length - 1;
            nested.Add(Tuple.Create(open, Close(bodyMask, open, '{', '}')));
        }
        foreach (Match declaration in Classes.Matches(bodyMask))
        {
            int open = declaration.Groups["open"].Index;
            nested.Add(Tuple.Create(open, Close(bodyMask, open, '{', '}')));
        }
        var returns = Regex.Matches(bodyMask, @"\breturn\b(?<value>[^;]*);");
        int completed = 0;
        foreach (Match statement in returns.Cast<Match>().Reverse())
        {
            if (nested.Any(range => range.Item1 < statement.Index && statement.Index < range.Item2)) continue;
            string value = body.Substring(statement.Groups["value"].Index, statement.Groups["value"].Length).Trim();
            string recorded = "{" + newline;
            if (type == "void")
            {
                if (value.Length != 0) recorded += "        " + value + ";" + newline;
                recorded += "        " + scopeName + ".Record(0);" + newline + "        return;";
            }
            else
            {
                recorded += "        const " + type + " " + resultName + " = " + value + ";" + newline +
                    "        " + scopeName + ".Record(" + resultName + ");" + newline +
                    "        return " + resultName + ";";
            }
            recorded += newline + "    }";
            body = body.Remove(statement.Index, statement.Length).Insert(statement.Index, recorded);
            ++completed;
        }
        if (completed == 0 && type != "void")
            throw new InvalidOperationException("ABI scope has no explicit completion path.");
        return "{" + newline + "    ::WinUIAbiTrace<::XamlTelemetry> " + scopeName +
            "(this, __FUNCSIG__, _ReturnAddress(), std::is_same<" + type + ", HRESULT>::value);" +
            newline + body + (type == "void" ? newline + "    " + scopeName + ".Record(0);" : "") +
            newline + "}";
    }

    public static WinUIAbiEdit InstrumentMacros(string source, bool sdk = false)
    {
        var result = new WinUIAbiEdit { Text = source };
        var definitions = Regex.Matches(source, @"(?m)^#define[ \t]+" +
            (sdk ? @"(?:InspectableClass|MixInHelper)\(" : @"\w+") +
            @"[^\r\n]*\\\r?\n(?:[^\r\n]*\\\r?\n)*[^\r\n]*");
        foreach (Match definition in definitions.Cast<Match>().Reverse())
        {
            int bodyStart = definition.Value.IndexOf('\n') + 1;
            if (bodyStart == 0) throw new InvalidOperationException("Expected a multiline WRL ABI macro.");
            string body = Regex.Replace(definition.Value.Substring(bodyStart), @"\\\r?\n", "\n");
            if (!Signatures.IsMatch(Tokens.Replace(body, m => new string(' ', m.Length)))) continue;
            string prefix = "struct WinUIAbiMacro {\n";
            string synthetic = prefix + body + "\n};";
            RegisterStaticMethods(synthetic);
            var edit = Instrument(synthetic, false, sdk);
            result.Existing += edit.Existing;
            if (edit.Added == 0) continue;
            body = edit.Text.Substring(prefix.Length, edit.Text.Length - prefix.Length - 3);
            string newline = definition.Value.Contains("\r\n") ? "\r\n" : "\n";
            body = Regex.Replace(body, @"\r?\n", " \\" + newline);
            string replacement = definition.Value.Substring(0, bodyStart) + body;
            result.Text = result.Text.Remove(definition.Index, definition.Length).Insert(definition.Index, replacement);
            result.Added += edit.Added;
        }
        return result;
    }

    public static WinUIAbiEdit Instrument(string source, bool generatedImplementation = false, bool sdk = false, bool projection = false)
    {
        string mask = Tokens.Replace(source, m => new string(m.Value.Select(c => c == '\n' || c == '\r' ? c : ' ').ToArray()));
        var classes = Classes.Matches(mask).Cast<Match>()
            .Select(m => Tuple.Create(m.Index, Close(mask, m.Groups["open"].Index, '{', '}'), m.Groups["name"].Value)).ToArray();
        var edits = new List<Tuple<int, int, string>>();
        var result = new WinUIAbiEdit { Text = source };
        string newline = source.Contains("\r\n") ? "\r\n" : "\n";
        foreach (Match signature in Signatures.Matches(mask))
        {
            // Version-forwarded Generated methods are direct implementation helpers.
            // Their interface_forwarder entry, not this helper, is the ABI boundary.
            if (signature.Groups["type"].Success &&
                (generatedImplementation || signature.Groups["name"].Value.Contains("Generated::")))
                continue;
            int argsEnd = Close(mask, signature.Index + signature.Length - 1, '(', ')');
            Match tail = Tail.Match(mask, argsEnd + 1);
            if (!tail.Success) continue; // Declaration, not an implementation.
            int open = tail.Index + tail.Length - 1;
            int end = Close(mask, open, '{', '}');
            int start = open;
            bool functionTry = tail.Groups["try"].Success;
            if (functionTry)
            {
                start = tail.Groups["try"].Index;
                bool caught = false;
                while (true)
                {
                    Match handler = Regex.Match(mask.Substring(end + 1), @"^\s*catch\s*\([^)]*\)\s*\{");
                    if (!handler.Success) break;
                    end = Close(mask, end + 1 + handler.Length - 1, '{', '}');
                    caught = true;
                }
                if (!caught && !mask.Substring(start, end - start + 1).Contains("MUX_CATCH_RETURN"))
                    throw new InvalidOperationException("Function-try ABI body has no catch handler.");
            }
            string original = source.Substring(start, end - start + 1);
            string[] nameParts = signature.Groups["name"].Value.Split(new[] {"::"}, StringSplitOptions.None);
            var owner = Owner(classes, signature.Index);
            string ownerName = nameParts.Length > 1 ? nameParts[nameParts.Length - 2] : owner == null ? "" : owner.Item3;
            // ModuleBase's calling-convention methods expose WRL linker metadata, not COM interfaces.
            if (sdk && ownerName == "ModuleBase") continue;
            bool instance = signature.Groups["name"].Value.Contains("::") ||
                owner != null;
            bool excluded = !instance || StaticMethods.Contains(ownerName + "::" + nameParts[nameParts.Length - 1]);
            if (excluded)
            {
                Match wrapper = Regex.Match(original, @"^\{\s*return\s+::WinUIAbiTrace<::XamlTelemetry>::Invoke\([\s\S]*?\[&\]\(\)\s*->\s*[^{}]+\{");
                if (wrapper.Success)
                {
                    int lambda = start + wrapper.Length - 1;
                    int lambdaEnd = Close(mask, lambda, '{', '}');
                    string inner = source.Substring(lambda + 1, lambdaEnd - lambda - 1);
                    if (inner.StartsWith(newline)) inner = inner.Substring(newline.Length);
                    if (inner.EndsWith(newline)) inner = inner.Substring(0, inner.Length - newline.Length);
                    edits.Add(Tuple.Create(start, end - start + 1, "{" + inner + "}"));
                    ++result.Removed;
                }
                continue;
            }
            string type = signature.Groups["type"].Success ? signature.Groups["type"].Value.Trim() : "HRESULT";
            if (type == "int32_t" && (projection || new[] { "QueryInterface", "GetIids", "GetRuntimeClassName", "GetTrustLevel" }.Contains(nameParts[nameParts.Length - 1])))
                type = "HRESULT";
            if (type == "VOID") type = "void";
            if (!Regex.IsMatch(type, @"^\w+(?:::\w+)*$|^(unsigned|signed)\s+(long|int|short)$"))
                throw new InvalidOperationException("Unsupported ABI return type: " + type);
            if (original.Contains("WinUIAbiTrace<"))
            {
                string adapted = original.Contains("abiTrace.Complete") ? original :
                    AdaptSuper(original, mask.Substring(start, end - start + 1), ownerName);
                if (type == "int32_t" || type == "long")
                {
                    adapted = Regex.Replace(adapted,
                        @"(^\{\s*return\s+::WinUIAbiTrace<::XamlTelemetry>::Invoke\([\s\S]*?\[&\]\(\)\s*->\s*)HRESULT\b",
                        match => match.Groups[1].Value + type);
                }
                if (adapted != original)
                {
                    edits.Add(Tuple.Create(start, end - start + 1, adapted));
                    ++result.Adapted;
                }
                ++result.Existing;
                continue;
            }
            // Keep the SDK's output-pointer postconditions visible to static analysis.
            if (sdk)
            {
                string scope = DirectBody(original, mask.Substring(start, end - start + 1), type, functionTry, newline);
                edits.Add(Tuple.Create(start, end - start + 1, scope));
                ++result.Added;
                continue;
            }
            if (ownerName == "WinUIAbiMacro" && mask.Substring(start, end - start + 1).Contains("__super"))
            {
                Match direct = Regex.Match(mask.Substring(start, end - start + 1),
                    @"^\{\s*return\s+(?<call>__super::\w+\s*\([\s\S]*\))\s*;\s*\}$");
                if (!direct.Success) throw new InvalidOperationException("Instrument the macro's __super body without changing its lexical scope.");
                string call = original.Substring(direct.Groups["call"].Index, direct.Groups["call"].Length);
                string scope = "{" + newline +
                    "    ::WinUIAbiTrace<::XamlTelemetry> abiTrace(this, __FUNCSIG__, _ReturnAddress(), " +
                    (type == "HRESULT" ? "true" : "false") + ");" + newline +
                    "    return abiTrace.Complete(" + call + ");" + newline + "}";
                edits.Add(Tuple.Create(start, end - start + 1, scope));
                ++result.Added;
                continue;
            }
            original = AdaptSuper(original, mask.Substring(start, end - start + 1), ownerName);
            string body = (functionTry ? original : original.Substring(1, original.Length - 2)).TrimEnd(' ', '\t', '\r', '\n');
            string replacement = "{" + newline +
                "    return ::WinUIAbiTrace<::XamlTelemetry>::Invoke(" + (instance ? "this" : "nullptr") +
                ", __FUNCSIG__, _ReturnAddress(), [&]() -> " + type + newline +
                "    {" + newline + body + newline + "    });" + newline + "}";
            edits.Add(Tuple.Create(start, end - start + 1, replacement));
            ++result.Added;
        }
        var ordered = edits.OrderBy(e => e.Item1).ToArray();
        for (int i = 1; i < ordered.Length; ++i)
            if (ordered[i - 1].Item1 + ordered[i - 1].Item2 > ordered[i].Item1)
                throw new InvalidOperationException("Overlapping ABI bodies require explicit instrumentation.");
        foreach (var edit in edits.OrderByDescending(e => e.Item1))
            result.Text = result.Text.Remove(edit.Item1, edit.Item2).Insert(edit.Item1, edit.Item3);
        return result;
    }
}
'@

if ($ProjectionDirectory) {
    if (-not (Test-Path -LiteralPath $ProjectionDirectory -PathType Container)) {
        throw "Projection directory does not exist: $ProjectionDirectory"
    }
    $SourceFiles = @(Get-ChildItem -LiteralPath $ProjectionDirectory -Filter '*.h' -File |
        ForEach-Object FullName)
}
if ($SdkWinRTDirectory) {
    if (-not $OverlayDirectory) { throw 'An SDK overlay requires an output directory.' }
    $SourceFiles = @((Join-Path $SdkWinRTDirectory 'wrl.h')) +
        @(Get-ChildItem -LiteralPath (Join-Path $SdkWinRTDirectory 'wrl') -Filter '*.h' -File | ForEach-Object FullName)
}
if (-not $SourceFiles) { throw 'Specify a projection directory or explicit source files.' }

$added = 0
$existing = 0
$changedFiles = 0
$removed = 0
$adapted = 0
$failures = [System.Collections.Generic.List[string]]::new()
$report = [System.Collections.Generic.List[object]]::new()
foreach ($path in $SourceFiles) {
    [WinUIAbiInstrumenter]::RegisterStaticMethods([System.Text.Encoding]::GetEncoding(28591).GetString([System.IO.File]::ReadAllBytes($path)))
}
foreach ($path in $SourceFiles) {
    $bytes = [System.IO.File]::ReadAllBytes($path)
    $encoding = [System.Text.UTF8Encoding]::new($false, $true)
    $bom = $bytes.Length -ge 3 -and $bytes[0] -eq 239 -and $bytes[1] -eq 187 -and $bytes[2] -eq 191
    try {
        $text = $encoding.GetString($bytes, $(if ($bom) { 3 } else { 0 }), $bytes.Length - $(if ($bom) { 3 } else { 0 }))
        $encoding = [System.Text.UTF8Encoding]::new($bom)
    }
    catch [System.Text.DecoderFallbackException] {
        # A one-to-one byte encoding preserves legacy source bytes during ASCII-only edits.
        $encoding = [System.Text.Encoding]::GetEncoding(28591)
        $text = $encoding.GetString($bytes)
    }
    try {
        $macros = [WinUIAbiInstrumenter]::InstrumentMacros($text, [bool]$SdkWinRTDirectory)
        $edit = [WinUIAbiInstrumenter]::Instrument(
            $(if ($macros) { $macros.Text } else { $text }),
            $path.EndsWith('.g.cpp', [System.StringComparison]::OrdinalIgnoreCase),
            [bool]$SdkWinRTDirectory,
            [bool]$ProjectionDirectory)
        $edit.Added += $macros.Added
        $edit.Existing += $macros.Existing
    }
    catch {
        if (-not $AuditOnly) { throw "ABI instrumentation failed for ${path}: $_" }
        $failures.Add("ABI instrumentation failed for ${path}: $_")
        continue
    }
    $added += $edit.Added
    $existing += $edit.Existing
    $removed += $edit.Removed
    $adapted += $edit.Adapted
    if ($edit.Added -or $edit.Existing -or $edit.Removed -or $edit.Adapted) {
        $report.Add([pscustomobject]@{Path=$path; Added=$edit.Added; Existing=$edit.Existing; Removed=$edit.Removed; Adapted=$edit.Adapted})
    }
    if ($edit.Added -or $edit.Removed -or $edit.Adapted -or $SdkWinRTDirectory) {
        ++$changedFiles
        if (-not $AuditOnly) {
            $include = "#include `"$TelemetryHeader`""
            if ($edit.Added -and -not $edit.Text.Contains($include)) {
                # PCH must remain the first include in translation units.
                $pch = [regex]::Match($edit.Text, '(?mi)^#include[ \t]+["<](?:pch|precomp|stdafx)[^">]*[">][^\r\n]*\r?\n')
                $newline = if ($edit.Text.Contains("`r`n")) { "`r`n" } else { "`n" }
                $offset = if ($pch.Success) { $pch.Index + $pch.Length } else { 0 }
                if ($SdkWinRTDirectory) {
                    $namespace = [regex]::Match($edit.Text, '(?m)^namespace Microsoft')
                    if (-not $namespace.Success) { throw "Cannot place telemetry after SDK includes in $path" }
                    $offset = $namespace.Index
                }
                $edit.Text = $edit.Text.Insert($offset, $include + $newline)
            }
            $destination = $path
            if ($SdkWinRTDirectory) {
                $destination = Join-Path $OverlayDirectory ([System.IO.Path]::GetRelativePath($SdkWinRTDirectory, $path))
                [void][System.IO.Directory]::CreateDirectory([System.IO.Path]::GetDirectoryName($destination))
            }
            if (-not [System.IO.File]::Exists($destination) -or
                [System.IO.File]::ReadAllText($destination, $encoding) -cne $edit.Text) {
                [System.IO.File]::WriteAllText($destination, $edit.Text, $encoding)
            }
        }
    }
}
Write-Output "WinUI ABI instrumentation: $added new entries, $existing existing entries, $removed excluded helpers removed, $adapted base-call bodies adapted, $changedFiles files."
if ($ReportPath) { $report | Export-Csv -LiteralPath $ReportPath -NoTypeInformation }
if ($failures.Count) { throw ($failures -join "`n") }
