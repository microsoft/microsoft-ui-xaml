// Copyright (c) Microsoft Corporation.
// Licensed under the MIT License.
//
// CoverageTools.cs - Shared core for the code coverage pipeline scripts, compiled at run time with
// Add-Type (see CoverageTools.ps1). C# 5 only: Windows PowerShell 5.1's Add-Type uses the
// .NET Framework compiler.
//
//   CoverageFileFilter  - which source files count: only files tracked in git (or, when no git
//                         file list is available, everything under the sources root except build
//                         output and restored NuGet packages).
//   TelemetryFilter     - ETW / telemetry code left out of the line and function numbers (whole
//                         telemetry files, ETW-guarded blocks and ETW / telemetry statements).
//   CoverageNames       - C++ name helpers (namespace separators, template-argument stripping).
//   FunctionCoverage    - function-level coverage from the raw merged Cobertura: per-instantiation
//                         de-duplication, lambda exclusion, template-instantiation merging, and
//                         CSV / JSON output.
//
// EXPERIMENTAL QUALITY.

using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Text;
using System.Text.RegularExpressions;
using System.Xml;

namespace WinUICoverage
{
    public sealed class CoverageFileFilter
    {
        private readonly HashSet<string> _tracked;
        private readonly Regex _sourcesRoot;

        // trackedFiles: repo-relative paths ('/' or '\' separators), or null to fall back to the
        // path rules below.
        public CoverageFileFilter(IEnumerable<string> trackedFiles, string sourcesRootPattern)
        {
            _sourcesRoot = new Regex(sourcesRootPattern, RegexOptions.IgnoreCase | RegexOptions.CultureInvariant);
            if (trackedFiles != null)
            {
                _tracked = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
                foreach (string f in trackedFiles)
                {
                    string t = (f ?? string.Empty).Trim();
                    if (t.Length > 0) { _tracked.Add(t.Replace('\\', '/')); }
                }
            }
        }

        public bool UsesGitFileList { get { return _tracked != null; } }
        public int TrackedFileCount { get { return _tracked == null ? 0 : _tracked.Count; } }

        // Path relative to the sources root with '/' separators, or the input when it is outside.
        public string ToRepoRelative(string path)
        {
            Match m = _sourcesRoot.Match(path ?? string.Empty);
            return m.Success ? path.Substring(m.Length).Replace('\\', '/') : path;
        }

        // Returns null when the file is kept, otherwise the reason it is excluded.
        public string GetExclusionReason(string path)
        {
            if (string.IsNullOrEmpty(path) || !_sourcesRoot.IsMatch(path)) { return "outside the sources root"; }
            string rel = ToRepoRelative(path);
            if (_tracked != null && _tracked.Contains(rel)) { return null; }
            string low = rel.ToLowerInvariant();
            if (low.StartsWith("buildoutput/", StringComparison.Ordinal) || low.StartsWith("obj/", StringComparison.Ordinal))
            {
                return "build output (not in the repo)";
            }
            if (low.StartsWith("packages/", StringComparison.Ordinal) || low.Contains("/packages/"))
            {
                return "restored NuGet package (not in the repo)";
            }
            return _tracked != null ? "not tracked in git" : null;
        }
    }

    public sealed class ExcludedLine
    {
        public int Line;
        public long Hits;
        public string Rule;
    }

    // Leaves ETW / telemetry code out of the line and function coverage numbers. Decided only from
    // the source text at the built commit and the ETW manifests tracked in git, so the same commit
    // always gives the same result. Four rules:
    //   file  - telemetry-only source files, by path (Telemetry\ folders, *TypeLogging.cpp/.h,
    //           MUXC's per-control <Name>Trace.h, XamlTelemetry.h/.cpp);
    //   guard - a block or statement guarded only by an ETW "enabled" check, e.g.
    //           `if (EventEnabledApiFunctionCallStart()) { XamlTelemetry::PublicApiCall(...); }` or
    //           `if (XamlProfilerTracing::IsProfilerEnabled()) { ... }` (the cached ETW provider state);
    //   call  - an ETW / telemetry statement (all of its lines): TraceLoggingWrite and friends,
    //           EventWrite*, XamlTelemetry::*, <Name>Telemetry::*, XamlProfilerTracing::*, MUXC's
    //           <NAME>_TRACE_INFO/VERBOSE/... macros, and Trace<Event>(...) / EventWrite<Event>(...) for
    //           every <event symbol="..."> declared in a tracked *.man manifest;
    //   scope_exit - a `wil::scope_exit([...] { ... });` declaration whose lambda only makes such calls
    //           (the "stop" event of a start/stop pair), all of its lines.
    public sealed class TelemetryFilter
    {
        public const string FileReason = "ETW/telemetry-only source file";
        public const string GuardRule = "guarded by an ETW enabled check";
        public const string CallRule = "ETW/telemetry statement";
        public const string ScopeExitRule = "ETW/telemetry-only scope_exit";

        private static readonly Regex FileRule = new Regex(
            @"(^|/)[Tt]elemetry/|TypeLogging\.(cpp|h)$|/[A-Z]\w*Trace\.(h|cpp)$|(^|/)XamlTelemetry\.(h|cpp)$",
            RegexOptions.CultureInvariant);
        private static readonly Regex Guard = new Regex(
            @"^\s*if\s*\(\s*(EventEnabled\w+|TraceLoggingProviderEnabled|\w*Trace(Logging)?\w*::\s*\w*IsEnabled\w*|\w*(Tracing|Telemetry|Profiler)\w*::\s*Is\w*Enabled\w*)\s*\(.*\)\s*\)\s*$",
            RegexOptions.CultureInvariant);
        private static readonly Regex Call = new Regex(
            @"^\s*(XamlTelemetry::\w+|XamlProfilerTracing::\w+|TraceLogging(Write|ProviderWrite|WriteActivity)\w*|EventWrite\w*|[A-Z][A-Z0-9]*_TRACE_(INFO|VERBOSE|PERF|ERROR|WARNING|DBG)\w*|TraceLoggingRegister\w*)\s*\(",
            RegexOptions.CultureInvariant);
        private static readonly Regex TelemetryClassCall = new Regex(@"^\s*(IFC\w*\()?\s*\w*Telemetry::\w+\s*\(", RegexOptions.CultureInvariant);
        private static readonly Regex ScopeExit = new Regex(@"\bscope_exit\s*\(\s*\[[^\]]*\]\s*(\(\s*\)\s*)?(mutable\s*)?(noexcept\s*)?", RegexOptions.CultureInvariant);
        private static readonly Regex ManifestEvent = new Regex(@"<event\b[^>]*?\bsymbol=""(\w+)""", RegexOptions.CultureInvariant | RegexOptions.Singleline);
        private static readonly Regex StringLiteral = new Regex(@"""(\\.|[^""\\])*""", RegexOptions.CultureInvariant);

        private readonly string _sourceRoot;
        private readonly CoverageFileFilter _files;
        private readonly Regex _eventCall;
        private readonly Dictionary<string, Dictionary<int, string>> _cache = new Dictionary<string, Dictionary<int, string>>(StringComparer.OrdinalIgnoreCase);

        // sourceRoot: checkout of the built commit. manifests: repo-relative paths of the ETW
        // manifests (*.man) whose event symbols name the Trace<Event>/EventWrite<Event> calls.
        public TelemetryFilter(string sourceRoot, IEnumerable<string> manifests, CoverageFileFilter files)
        {
            _sourceRoot = sourceRoot;
            _files = files;
            var events = new SortedSet<string>(StringComparer.Ordinal);
            if (manifests != null)
            {
                foreach (string m in manifests)
                {
                    string path = Path.Combine(sourceRoot, m.Replace('/', Path.DirectorySeparatorChar));
                    if (!File.Exists(path)) { continue; }
                    foreach (Match e in ManifestEvent.Matches(File.ReadAllText(path))) { events.Add(e.Groups[1].Value); }
                }
            }
            EventCount = events.Count;
            if (events.Count > 0)
            {
                var names = new List<string>(events);
                names.Sort(delegate (string a, string b) { int d = b.Length.CompareTo(a.Length); return d != 0 ? d : string.CompareOrdinal(a, b); });
                _eventCall = new Regex(@"^\s*(\w+\s*=\s*)?(Trace|EventWrite)(" + string.Join("|", names.ToArray()) + @")\s*\(", RegexOptions.CultureInvariant | RegexOptions.Compiled);
            }
        }

        public int EventCount { get; private set; }

        // Null when the file is kept, otherwise why the whole file is left out.
        public string GetFileReason(string path)
        {
            return FileRule.IsMatch(_files.ToRepoRelative(path ?? string.Empty)) ? FileReason : null;
        }

        // Telemetry lines of the file (line number -> rule); empty when the source is not available.
        public Dictionary<int, string> GetLines(string path)
        {
            string rel = _files.ToRepoRelative(path ?? string.Empty);
            Dictionary<int, string> lines;
            if (_cache.TryGetValue(rel, out lines)) { return lines; }
            lines = new Dictionary<int, string>();
            string full = Path.Combine(_sourceRoot, rel.Replace('/', Path.DirectorySeparatorChar));
            if (!Path.IsPathRooted(rel) && File.Exists(full))
            {
                string[] src = File.ReadAllLines(full);
                Classify(src, lines);
            }
            _cache[rel] = lines;
            return lines;
        }

        // Removes the file's telemetry lines from `lines` (line number -> hits) and returns them,
        // sorted by line number.
        public List<ExcludedLine> RemoveLines(string path, Dictionary<int, long> lines)
        {
            var removed = new List<ExcludedLine>();
            Dictionary<int, string> telemetry = GetLines(path);
            if (telemetry.Count == 0) { return removed; }
            foreach (KeyValuePair<int, string> t in telemetry)
            {
                long hits;
                if (lines.TryGetValue(t.Key, out hits)) { removed.Add(new ExcludedLine { Line = t.Key, Hits = hits, Rule = t.Value }); }
            }
            foreach (ExcludedLine r in removed) { lines.Remove(r.Line); }
            removed.Sort(delegate (ExcludedLine a, ExcludedLine b) { return a.Line.CompareTo(b.Line); });
            return removed;
        }

        // Cheap pre-check: every rule except scope_exit needs one of these tokens on the line.
        private static bool MayBeTelemetry(string line)
        {
            return line.IndexOf("Trace", StringComparison.Ordinal) >= 0
                || line.IndexOf("_TRACE_", StringComparison.Ordinal) >= 0
                || line.IndexOf("Telemetry", StringComparison.Ordinal) >= 0
                || line.IndexOf("Tracing", StringComparison.Ordinal) >= 0
                || line.IndexOf("Profiler", StringComparison.Ordinal) >= 0
                || line.IndexOf("EventEnabled", StringComparison.Ordinal) >= 0
                || line.IndexOf("EventWrite", StringComparison.Ordinal) >= 0;
        }

        private bool IsCall(string line)
        {
            if (Call.IsMatch(line) || TelemetryClassCall.IsMatch(line)) { return true; }
            return _eventCall != null
                && (line.IndexOf("Trace", StringComparison.Ordinal) >= 0 || line.IndexOf("EventWrite", StringComparison.Ordinal) >= 0)
                && _eventCall.IsMatch(line);
        }

        private void Classify(string[] src, Dictionary<int, string> tel)
        {
            int i = 0;
            while (i < src.Length)
            {
                string line = src[i];
                if (line.IndexOf("scope_exit", StringComparison.Ordinal) >= 0)
                {
                    int last = TelemetryScopeExitEnd(src, i);
                    if (last >= 0)
                    {
                        for (int k = i; k <= last; k++) { tel[k + 1] = ScopeExitRule; }
                        i = last + 1;
                        continue;
                    }
                }
                if (!MayBeTelemetry(line)) { i++; continue; }
                if (Guard.IsMatch(line))
                {
                    tel[i + 1] = GuardRule;
                    int j = i + 1;
                    while (j < src.Length && src[j].Trim().Length == 0) { j++; }
                    if (j < src.Length && src[j].Trim() == "{")
                    {
                        int depth = 0, k = j, last = Math.Min(j + 200, src.Length);
                        for (; k < last; k++)
                        {
                            depth += Count(src[k], '{') - Count(src[k], '}');
                            tel[k + 1] = GuardRule;
                            if (depth == 0) { break; }
                        }
                        i = Math.Min(k, last - 1) + 1;
                        continue;
                    }
                    if (j >= src.Length) { break; }
                    int end = StatementEnd(src, j);
                    for (int k = j; k <= end; k++) { tel[k + 1] = GuardRule; }
                    i = end + 1;
                    continue;
                }
                if (IsCall(line))
                {
                    int end = StatementEnd(src, i);
                    for (int k = i; k <= end; k++) { tel[k + 1] = CallRule; }
                    i = end + 1;
                    continue;
                }
                i++;
            }
        }

        // Last line of a `... scope_exit([...] { <only ETW / telemetry calls> });` declaration that starts
        // at line i, or -1 when line i has no such declaration (other code in the lambda, nested
        // blocks, or no lambda body right after the capture list).
        private int TelemetryScopeExitEnd(string[] src, int i)
        {
            Match m = ScopeExit.Match(src[i]);
            if (!m.Success) { return -1; }
            var text = new StringBuilder();
            var lineEnds = new List<int>();
            for (int j = i; j < Math.Min(i + 30, src.Length); j++)
            {
                string code = j == i ? src[j].Substring(m.Index + m.Length) : src[j];
                int comment = code.IndexOf("//", StringComparison.Ordinal);
                if (comment >= 0) { code = code.Substring(0, comment); }
                text.Append(StringLiteral.Replace(code, "\"\"")).Append('\n');
                lineEnds.Add(text.Length);
            }
            string t = text.ToString();
            int open = t.IndexOf('{');
            if (open < 0 || t.Substring(0, open).Trim().Length != 0) { return -1; }
            int depth = 0, close = -1;
            for (int q = open; q < t.Length && close < 0; q++)
            {
                if (t[q] == '{') { depth++; }
                else if (t[q] == '}' && --depth == 0) { close = q; }
            }
            if (close < 0) { return -1; }
            string body = t.Substring(open + 1, close - open - 1);
            if (body.IndexOf('{') >= 0) { return -1; }
            var statements = new List<string>();
            int parens = 0, start = 0;
            for (int q = 0; q < body.Length; q++)
            {
                if (body[q] == '(') { parens++; }
                else if (body[q] == ')') { parens--; }
                else if (body[q] == ';' && parens == 0) { statements.Add(body.Substring(start, q - start)); start = q + 1; }
            }
            statements.Add(body.Substring(start));
            int calls = 0;
            foreach (string s in statements)
            {
                string stmt = s.Replace('\n', ' ').Trim();
                if (stmt.Length == 0) { continue; }
                if (!IsCall(stmt)) { return -1; }
                calls++;
            }
            if (calls == 0) { return -1; }
            int semicolon = t.IndexOf(';', close);
            int endOffset = semicolon >= 0 ? semicolon : close;
            for (int k = 0; k < lineEnds.Count; k++)
            {
                if (endOffset < lineEnds[k]) { return i + k; }
            }
            return -1;
        }

        // Last line of the statement starting at line i (parentheses balanced, ends with ';' or ')').
        private static int StatementEnd(string[] src, int i)
        {
            int depth = 0;
            for (int j = i; j < Math.Min(i + 40, src.Length); j++)
            {
                string code = src[j];
                int comment = code.IndexOf("//", StringComparison.Ordinal);
                if (comment >= 0) { code = code.Substring(0, comment); }
                code = StringLiteral.Replace(code, "\"\"").TrimEnd();
                depth += Count(code, '(') - Count(code, ')');
                if (depth <= 0 && (code.EndsWith(";", StringComparison.Ordinal) || code.EndsWith(")", StringComparison.Ordinal))) { return j; }
            }
            return i;
        }

        private static int Count(string s, char c)
        {
            int n = 0;
            foreach (char ch in s) { if (ch == c) { n++; } }
            return n;
        }
    }

    public static class CoverageNames
    {
        // operator<, operator<<, operator-> ... are names, not template brackets.
        private static readonly Regex Operator = new Regex(@"\Goperator\s*(<<=|>>=|<=>|<<|>>|<=|>=|->\*|->|<|>)", RegexOptions.CultureInvariant);

        // dotnet-coverage joins namespace and class with '.'; use '::' outside template brackets.
        public static string NsToCpp(string name)
        {
            return Rewrite(name, false);
        }

        // IndexPath::CreateFromIndices<std::vector<int>> -> IndexPath::CreateFromIndices
        public static string StripTemplateArguments(string name)
        {
            return Rewrite(name, true);
        }

        private static string Rewrite(string name, bool strip)
        {
            if (string.IsNullOrEmpty(name)) { return name ?? string.Empty; }
            var sb = new StringBuilder(name.Length);
            int depth = 0, i = 0;
            while (i < name.Length)
            {
                if (name[i] == 'o' && (i == 0 || !IsIdentifierChar(name[i - 1])))
                {
                    Match m = Operator.Match(name, i);
                    if (m.Success)
                    {
                        if (!strip || depth == 0) { sb.Append(m.Value); }
                        i += m.Length;
                        continue;
                    }
                }
                char ch = name[i++];
                if (ch == '<')
                {
                    depth++;
                    if (!strip) { sb.Append(ch); }
                }
                else if (ch == '>')
                {
                    if (!strip) { sb.Append(ch); }
                    if (depth > 0) { depth--; }
                }
                else if (depth == 0 && ch == '.' && !strip) { sb.Append("::"); }
                else if (!strip || depth == 0) { sb.Append(ch); }
            }
            return sb.ToString();
        }

        private static bool IsIdentifierChar(char c)
        {
            return char.IsLetterOrDigit(c) || c == '_';
        }
    }

    public sealed class Instantiation
    {
        public string Name;
        public bool Hit;
    }

    public sealed class FunctionRecord
    {
        public string Module;
        public string File;        // repo-relative, '/' separators
        public string SourcePath;  // as in the report (build-agent absolute path)
        public string Name;
        public int StartLine;
        public int EndLine;
        public int CoveredLines;
        public int CoverableLines;
        public Dictionary<int, int> Lines;
        public List<Instantiation> Instantiations;

        public bool Covered { get { return CoveredLines > 0; } }
        public int InstantiationsHit
        {
            get { int n = 0; foreach (Instantiation i in Instantiations) { if (i.Hit) { n++; } } return n; }
        }
        // A template definition: more than one instantiation, or one whose name differs.
        public bool IsTemplate
        {
            get { return Instantiations.Count > 1 || (Instantiations.Count == 1 && Instantiations[0].Name != Name); }
        }
    }

    public sealed class ModuleFunctionStats
    {
        public string Module;
        public int RawMethodEntries;
        public int ExcludedEntriesByFileRule;
        public int ExcludedEntriesByTelemetryRule;
        public int ExcludedLambdas;
    }

    public sealed class FunctionCoverageResult
    {
        public bool MergeTemplates;
        public List<FunctionRecord> Functions = new List<FunctionRecord>();
        public SortedDictionary<string, ModuleFunctionStats> Modules = new SortedDictionary<string, ModuleFunctionStats>(StringComparer.OrdinalIgnoreCase);
    }

    public static class FunctionCoverage
    {
        private sealed class Group
        {
            public string Module;
            public string File;
            public string SourcePath;
            public string Name;
            public List<Dictionary<int, int>> Copies = new List<Dictionary<int, int>>();
        }

        private sealed class Cluster<T>
        {
            public HashSet<int> LineSet = new HashSet<int>();
            public Dictionary<int, int> Lines = new Dictionary<int, int>();
            public List<T> Payloads = new List<T>();
        }

        // Rules:
        //  * only methods in files kept by the filter;
        //  * telemetry (optional): methods in telemetry-only files are dropped, ETW / telemetry
        //    lines are removed from every method, and a method left with no lines is dropped;
        //  * lambdas (name contains "<lambda") are dropped;
        //  * the merge engine repeats a method once per contributing input: copies of the same
        //    (module, file, name) are merged when their line sets overlap (max hits per line), and
        //    copies with disjoint lines are overloads and stay separate (signatures are empty);
        //  * mergeTemplates: instantiations of one template definition (same file, same name
        //    without template arguments, overlapping lines) become one function; a line is covered
        //    if any instantiation hit it.
        public static FunctionCoverageResult Build(string rawCobertura, CoverageFileFilter filter, bool mergeTemplates)
        {
            return Build(rawCobertura, filter, mergeTemplates, null);
        }

        public static FunctionCoverageResult Build(string rawCobertura, CoverageFileFilter filter, bool mergeTemplates, TelemetryFilter telemetry)
        {
            var result = new FunctionCoverageResult { MergeTemplates = mergeTemplates };
            var groups = new Dictionary<string, Group>(StringComparer.Ordinal);
            var lambdas = new Dictionary<string, Group>(StringComparer.Ordinal);
            ModuleFunctionStats stats = null;
            string module = null, sourcePath = null, rel = null, cls = null, className = null;
            bool excluded = false, telemetryFile = false;
            Dictionary<int, string> telemetryLines = null;

            var settings = new XmlReaderSettings { DtdProcessing = DtdProcessing.Ignore, XmlResolver = null, IgnoreWhitespace = true, IgnoreComments = true };
            using (XmlReader reader = XmlReader.Create(rawCobertura, settings))
            {
                while (reader.Read())
                {
                    if (reader.NodeType != XmlNodeType.Element) { continue; }
                    switch (reader.Name)
                    {
                        case "package":
                            module = reader.GetAttribute("name") ?? "(unnamed)";
                            if (!result.Modules.TryGetValue(module, out stats))
                            {
                                stats = new ModuleFunctionStats { Module = module };
                                result.Modules[module] = stats;
                            }
                            break;
                        case "class":
                            sourcePath = reader.GetAttribute("filename") ?? reader.GetAttribute("name") ?? string.Empty;
                            className = reader.GetAttribute("name") ?? string.Empty;
                            excluded = filter.GetExclusionReason(sourcePath) != null;
                            telemetryFile = !excluded && telemetry != null && telemetry.GetFileReason(sourcePath) != null;
                            telemetryLines = null;
                            rel = filter.ToRepoRelative(sourcePath);
                            cls = className == sourcePath ? string.Empty : CoverageNames.NsToCpp(className);
                            break;
                        case "method":
                            if (stats == null) { break; }
                            stats.RawMethodEntries++;
                            string method = CoverageNames.NsToCpp(reader.GetAttribute("name") ?? string.Empty) + (reader.GetAttribute("signature") ?? string.Empty);
                            var lines = ReadMethodLines(reader);
                            if (lines.Count == 0) { break; }
                            if (excluded) { stats.ExcludedEntriesByFileRule++; break; }
                            if (telemetryFile) { stats.ExcludedEntriesByTelemetryRule++; break; }
                            if (telemetry != null)
                            {
                                if (telemetryLines == null) { telemetryLines = telemetry.GetLines(sourcePath); }
                                foreach (int t in new List<int>(lines.Keys)) { if (telemetryLines.ContainsKey(t)) { lines.Remove(t); } }
                                if (lines.Count == 0) { stats.ExcludedEntriesByTelemetryRule++; break; }
                            }
                            string full = cls.Length > 0 ? cls + "::" + method : method;
                            var target = full.IndexOf("<lambda", StringComparison.Ordinal) >= 0 ? lambdas : groups;
                            string key = module + "\u0001" + rel + "\u0001" + full;
                            Group g;
                            if (!target.TryGetValue(key, out g))
                            {
                                g = new Group { Module = module, File = rel, SourcePath = sourcePath, Name = full };
                                target[key] = g;
                            }
                            g.Copies.Add(lines);
                            break;
                    }
                }
            }

            foreach (Group g in lambdas.Values)
            {
                result.Modules[g.Module].ExcludedLambdas += ClusterLines(g.Copies, new List<object>(new object[g.Copies.Count])).Count;
            }

            // Level 1: one record per instantiation (duplicate entries merged, overloads kept apart).
            var instances = new List<FunctionRecord>();
            foreach (Group g in groups.Values)
            {
                foreach (Cluster<object> c in ClusterLines(g.Copies, new List<object>(new object[g.Copies.Count])))
                {
                    instances.Add(NewRecord(g.Module, g.File, g.SourcePath, g.Name, c.Lines,
                        new List<Instantiation> { new Instantiation { Name = g.Name, Hit = CountCovered(c.Lines) > 0 } }));
                }
            }

            if (!mergeTemplates)
            {
                result.Functions = instances;
            }
            else
            {
                // Level 2: one record per template definition.
                var byDefinition = new Dictionary<string, List<FunctionRecord>>(StringComparer.Ordinal);
                foreach (FunctionRecord r in instances)
                {
                    string key = r.Module + "\u0001" + r.File + "\u0001" + CoverageNames.StripTemplateArguments(r.Name);
                    List<FunctionRecord> list;
                    if (!byDefinition.TryGetValue(key, out list)) { list = new List<FunctionRecord>(); byDefinition[key] = list; }
                    list.Add(r);
                }
                foreach (List<FunctionRecord> list in byDefinition.Values)
                {
                    var copies = new List<Dictionary<int, int>>();
                    foreach (FunctionRecord r in list) { copies.Add(r.Lines); }
                    foreach (Cluster<FunctionRecord> c in ClusterLines(copies, list))
                    {
                        FunctionRecord first = c.Payloads[0];
                        var insts = new List<Instantiation>();
                        foreach (FunctionRecord r in c.Payloads) { insts.Add(r.Instantiations[0]); }
                        insts.Sort(delegate (Instantiation a, Instantiation b) { return string.CompareOrdinal(a.Name, b.Name); });
                        result.Functions.Add(NewRecord(first.Module, first.File, first.SourcePath,
                            CoverageNames.StripTemplateArguments(first.Name), c.Lines, insts));
                    }
                }
            }

            result.Functions.Sort(delegate (FunctionRecord a, FunctionRecord b)
            {
                int d = string.Compare(a.Module, b.Module, StringComparison.OrdinalIgnoreCase);
                if (d == 0) { d = string.Compare(a.File, b.File, StringComparison.OrdinalIgnoreCase); }
                if (d == 0) { d = a.StartLine.CompareTo(b.StartLine); }
                if (d == 0) { d = string.CompareOrdinal(a.Name, b.Name); }
                return d;
            });
            return result;
        }

        private static Dictionary<int, int> ReadMethodLines(XmlReader reader)
        {
            var lines = new Dictionary<int, int>();
            using (XmlReader sub = reader.ReadSubtree())
            {
                while (sub.Read())
                {
                    if (sub.NodeType != XmlNodeType.Element || sub.Name != "line") { continue; }
                    int number, hits, existing;
                    long rawHits;
                    if (!int.TryParse(sub.GetAttribute("number"), NumberStyles.Integer, CultureInfo.InvariantCulture, out number)) { continue; }
                    // Only hit / not hit matters here, so a count beyond Int32.MaxValue is clamped rather than dropped.
                    if (!long.TryParse(sub.GetAttribute("hits"), NumberStyles.Integer, CultureInfo.InvariantCulture, out rawHits)) { rawHits = 0; }
                    hits = (int)Math.Min(rawHits, int.MaxValue);
                    if (!lines.TryGetValue(number, out existing) || hits > existing) { lines[number] = hits; }
                }
            }
            return lines;
        }

        // Groups line dictionaries whose line sets overlap (transitively); merged hits are the max.
        private static List<Cluster<T>> ClusterLines<T>(List<Dictionary<int, int>> copies, List<T> payloads)
        {
            var order = new List<int>();
            for (int i = 0; i < copies.Count; i++) { order.Add(i); }
            order.Sort(delegate (int a, int b) { return MinKey(copies[a]).CompareTo(MinKey(copies[b])); });

            var clusters = new List<Cluster<T>>();
            foreach (int idx in order)
            {
                Dictionary<int, int> lines = copies[idx];
                Cluster<T> target = null;
                for (int c = 0; c < clusters.Count; c++)
                {
                    if (!Overlaps(clusters[c].LineSet, lines)) { continue; }
                    if (target == null) { target = clusters[c]; continue; }
                    Absorb(target, clusters[c]);
                    clusters.RemoveAt(c);
                    c--;
                }
                if (target == null) { target = new Cluster<T>(); clusters.Add(target); }
                foreach (KeyValuePair<int, int> kv in lines)
                {
                    int existing;
                    target.LineSet.Add(kv.Key);
                    if (!target.Lines.TryGetValue(kv.Key, out existing) || kv.Value > existing) { target.Lines[kv.Key] = kv.Value; }
                }
                target.Payloads.Add(payloads[idx]);
            }
            return clusters;
        }

        private static void Absorb<T>(Cluster<T> into, Cluster<T> from)
        {
            foreach (KeyValuePair<int, int> kv in from.Lines)
            {
                int existing;
                into.LineSet.Add(kv.Key);
                if (!into.Lines.TryGetValue(kv.Key, out existing) || kv.Value > existing) { into.Lines[kv.Key] = kv.Value; }
            }
            into.Payloads.AddRange(from.Payloads);
        }

        private static bool Overlaps(HashSet<int> set, Dictionary<int, int> lines)
        {
            foreach (int k in lines.Keys) { if (set.Contains(k)) { return true; } }
            return false;
        }

        private static int MinKey(Dictionary<int, int> d)
        {
            int min = int.MaxValue;
            foreach (int k in d.Keys) { if (k < min) { min = k; } }
            return min;
        }

        private static int CountCovered(Dictionary<int, int> lines)
        {
            int n = 0;
            foreach (int h in lines.Values) { if (h > 0) { n++; } }
            return n;
        }

        private static FunctionRecord NewRecord(string module, string file, string sourcePath, string name, Dictionary<int, int> lines, List<Instantiation> insts)
        {
            int min = int.MaxValue, max = int.MinValue;
            foreach (int k in lines.Keys) { if (k < min) { min = k; } if (k > max) { max = k; } }
            return new FunctionRecord
            {
                Module = module, File = file, SourcePath = sourcePath, Name = name,
                StartLine = min, EndLine = max, CoveredLines = CountCovered(lines), CoverableLines = lines.Count,
                Lines = lines, Instantiations = insts
            };
        }

        // ---- Output ----------------------------------------------------------------------------

        public static void WriteFunctionCsv(FunctionCoverageResult result, string path)
        {
            using (var w = new StreamWriter(path, false, new UTF8Encoding(false)))
            {
                w.WriteLine("Module,File,Function,StartLine,EndLine,CoveredLines,CoverableLines,Covered,Instantiations,InstantiationsHit");
                foreach (FunctionRecord r in result.Functions)
                {
                    w.WriteLine(string.Join(",", new string[] {
                        Csv(r.Module + ".dll"), Csv(r.File), Csv(r.Name), Num(r.StartLine), Num(r.EndLine), Num(r.CoveredLines),
                        Num(r.CoverableLines), r.Covered ? "True" : "False", Num(r.Instantiations.Count), Num(r.InstantiationsHit) }));
                }
            }
        }

        public static void WriteInstantiationCsv(FunctionCoverageResult result, string path)
        {
            using (var w = new StreamWriter(path, false, new UTF8Encoding(false)))
            {
                w.WriteLine("Module,File,Function,StartLine,Instantiation,InstantiationHit");
                foreach (FunctionRecord r in result.Functions)
                {
                    if (!r.IsTemplate) { continue; }
                    foreach (Instantiation i in r.Instantiations)
                    {
                        w.WriteLine(string.Join(",", new string[] {
                            Csv(r.Module + ".dll"), Csv(r.File), Csv(r.Name), Num(r.StartLine), Csv(i.Name), i.Hit ? "True" : "False" }));
                    }
                }
            }
        }

        // [{Module, Functions, CoveredFunctions, FunctionCoverage, TemplateFunctions, ...}]
        public static string SummaryJson(FunctionCoverageResult result)
        {
            var sb = new StringBuilder("[");
            bool firstModule = true;
            foreach (ModuleFunctionStats s in result.Modules.Values)
            {
                int functions = 0, covered = 0, templates = 0, partial = 0, inst = 0, instHit = 0;
                var files = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
                foreach (FunctionRecord r in result.Functions)
                {
                    if (!string.Equals(r.Module, s.Module, StringComparison.OrdinalIgnoreCase)) { continue; }
                    functions++;
                    if (r.Covered) { covered++; }
                    files.Add(r.File);
                    inst += r.Instantiations.Count;
                    int hit = r.InstantiationsHit;
                    instHit += hit;
                    if (r.IsTemplate)
                    {
                        templates++;
                        if (hit > 0 && hit < r.Instantiations.Count) { partial++; }
                    }
                }
                if (!firstModule) { sb.Append(','); }
                firstModule = false;
                double pct = functions > 0 ? Math.Round(100.0 * covered / functions, 2) : 0;
                sb.Append("{\"Module\":").Append(Json(s.Module + ".dll"))
                  .Append(",\"Functions\":").Append(Num(functions))
                  .Append(",\"CoveredFunctions\":").Append(Num(covered))
                  .Append(",\"FunctionCoverage\":").Append(pct.ToString("0.##", CultureInfo.InvariantCulture))
                  .Append(",\"TemplateFunctions\":").Append(Num(templates))
                  .Append(",\"PartiallyCoveredTemplates\":").Append(Num(partial))
                  .Append(",\"Instantiations\":").Append(Num(inst))
                  .Append(",\"InstantiationsHit\":").Append(Num(instHit))
                  .Append(",\"FilesWithFunctions\":").Append(Num(files.Count))
                  .Append(",\"RawMethodEntries\":").Append(Num(s.RawMethodEntries))
                  .Append(",\"ExcludedLambdaFunctions\":").Append(Num(s.ExcludedLambdas))
                  .Append(",\"ExcludedMethodEntriesByFileRule\":").Append(Num(s.ExcludedEntriesByFileRule))
                  .Append(",\"ExcludedMethodEntriesByTelemetryRule\":").Append(Num(s.ExcludedEntriesByTelemetryRule))
                  .Append('}');
            }
            return sb.Append(']').ToString();
        }

        // {"<Module>.dll": [[file, [[name, start, end, covered, coverable, [[instName, hit], ...]], ...]], ...]}
        public static string ReportDataJson(FunctionCoverageResult result)
        {
            var sb = new StringBuilder("{");
            string module = null, file = null;
            bool firstModule = true, firstFile = true, firstFunction = true;
            foreach (FunctionRecord r in result.Functions)
            {
                if (!string.Equals(r.Module, module, StringComparison.OrdinalIgnoreCase))
                {
                    if (module != null) { sb.Append("]]]"); }
                    if (!firstModule) { sb.Append(','); }
                    firstModule = false;
                    module = r.Module;
                    file = null;
                    firstFile = true;
                    sb.Append(Json(module + ".dll")).Append(":[");
                }
                if (!string.Equals(r.File, file, StringComparison.Ordinal))
                {
                    if (file != null) { sb.Append("]]"); }
                    if (!firstFile) { sb.Append(','); }
                    firstFile = false;
                    file = r.File;
                    firstFunction = true;
                    sb.Append('[').Append(Json(file)).Append(",[");
                }
                if (!firstFunction) { sb.Append(','); }
                firstFunction = false;
                sb.Append('[').Append(Json(r.Name)).Append(',').Append(Num(r.StartLine)).Append(',').Append(Num(r.EndLine))
                  .Append(',').Append(Num(r.CoveredLines)).Append(',').Append(Num(r.CoverableLines)).Append(",[");
                if (r.IsTemplate)
                {
                    for (int i = 0; i < r.Instantiations.Count; i++)
                    {
                        if (i > 0) { sb.Append(','); }
                        sb.Append('[').Append(Json(r.Instantiations[i].Name)).Append(',').Append(r.Instantiations[i].Hit ? '1' : '0').Append(']');
                    }
                }
                sb.Append("]]");
            }
            if (module != null) { sb.Append("]]]"); }
            return sb.Append('}').ToString();
        }

        private static string Num(long n) { return n.ToString(CultureInfo.InvariantCulture); }

        private static string Csv(string s)
        {
            if (s == null) { return string.Empty; }
            return s.IndexOfAny(new[] { ',', '"', '\n', '\r' }) >= 0 ? "\"" + s.Replace("\"", "\"\"") + "\"" : s;
        }

        private static string Json(string s)
        {
            var sb = new StringBuilder(s.Length + 2);
            sb.Append('"');
            foreach (char c in s)
            {
                switch (c)
                {
                    case '"': sb.Append("\\\""); break;
                    case '\\': sb.Append("\\\\"); break;
                    // '<' is escaped so the JSON can be embedded in a <script> block safely.
                    case '<': sb.Append("\\u003c"); break;
                    case '\n': sb.Append("\\n"); break;
                    case '\r': sb.Append("\\r"); break;
                    case '\t': sb.Append("\\t"); break;
                    default:
                        if (c < 0x20) { sb.Append("\\u").Append(((int)c).ToString("x4", CultureInfo.InvariantCulture)); }
                        else { sb.Append(c); }
                        break;
                }
            }
            return sb.Append('"').ToString();
        }
    }
}
