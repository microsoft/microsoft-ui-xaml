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
//   CoverageNames       - C++ name helpers (namespace separators, template-argument stripping).
//   FunctionCoverage    - function-level coverage from the raw merged Cobertura: per-instantiation
//                         de-duplication, lambda exclusion, template-instantiation merging, CSV /
//                         JSON output, and the Cobertura file uploaded to the Windows Code Coverage
//                         service (filtered lines plus <methods>).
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
        //  * lambdas (name contains "<lambda") are dropped;
        //  * the merge engine repeats a method once per contributing input: copies of the same
        //    (module, file, name) are merged when their line sets overlap (max hits per line), and
        //    copies with disjoint lines are overloads and stay separate (signatures are empty);
        //  * mergeTemplates: instantiations of one template definition (same file, same name
        //    without template arguments, overlapping lines) become one function; a line is covered
        //    if any instantiation hit it.
        public static FunctionCoverageResult Build(string rawCobertura, CoverageFileFilter filter, bool mergeTemplates)
        {
            var result = new FunctionCoverageResult { MergeTemplates = mergeTemplates };
            var groups = new Dictionary<string, Group>(StringComparer.Ordinal);
            var lambdas = new Dictionary<string, Group>(StringComparer.Ordinal);
            ModuleFunctionStats stats = null;
            string module = null, sourcePath = null, rel = null, cls = null, className = null;
            bool excluded = false;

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
                    if (!int.TryParse(sub.GetAttribute("number"), NumberStyles.Integer, CultureInfo.InvariantCulture, out number)) { continue; }
                    if (!int.TryParse(sub.GetAttribute("hits"), NumberStyles.Integer, CultureInfo.InvariantCulture, out hits)) { hits = 0; }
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

        // The Cobertura uploaded to the Windows Code Coverage service for one DLL: the filtered,
        // corrected file lines from Repair-CodeCoverage.ps1 plus <methods> for this DLL's functions.
        // Repo-relative '/' paths with no <sources> element (a single <source> makes ReportGenerator
        // prefix every path with it), and the lowercase DLL file name as the package name.
        public static void WriteUploadCobertura(string correctedCobertura, string module, FunctionCoverageResult result,
            CoverageFileFilter filter, string outputPath)
        {
            var fileLines = new SortedDictionary<string, Dictionary<int, int>>(StringComparer.OrdinalIgnoreCase);
            var settings = new XmlReaderSettings { DtdProcessing = DtdProcessing.Ignore, XmlResolver = null, IgnoreWhitespace = true };
            using (XmlReader reader = XmlReader.Create(correctedCobertura, settings))
            {
                Dictionary<int, int> current = null;
                while (reader.Read())
                {
                    if (reader.NodeType != XmlNodeType.Element) { continue; }
                    if (reader.Name == "class")
                    {
                        string rel = filter.ToRepoRelative(reader.GetAttribute("filename") ?? reader.GetAttribute("name") ?? string.Empty);
                        if (!fileLines.TryGetValue(rel, out current)) { current = new Dictionary<int, int>(); fileLines[rel] = current; }
                    }
                    else if (reader.Name == "line" && current != null)
                    {
                        int number, hits, existing;
                        if (!int.TryParse(reader.GetAttribute("number"), NumberStyles.Integer, CultureInfo.InvariantCulture, out number)) { continue; }
                        if (!int.TryParse(reader.GetAttribute("hits"), NumberStyles.Integer, CultureInfo.InvariantCulture, out hits)) { hits = 0; }
                        if (!current.TryGetValue(number, out existing) || hits > existing) { current[number] = hits; }
                    }
                }
            }

            var methods = new Dictionary<string, List<FunctionRecord>>(StringComparer.OrdinalIgnoreCase);
            foreach (FunctionRecord r in result.Functions)
            {
                if (!string.Equals(r.Module, module, StringComparison.OrdinalIgnoreCase)) { continue; }
                List<FunctionRecord> list;
                if (!methods.TryGetValue(r.File, out list)) { list = new List<FunctionRecord>(); methods[r.File] = list; }
                list.Add(r);
            }

            long total = 0, covered = 0;
            foreach (Dictionary<int, int> d in fileLines.Values) { total += d.Count; covered += CountCovered(d); }

            var ws = new XmlWriterSettings { Indent = false, Encoding = new UTF8Encoding(false) };
            using (XmlWriter w = XmlWriter.Create(outputPath, ws))
            {
                w.WriteStartDocument();
                w.WriteStartElement("coverage");
                w.WriteAttributeString("line-rate", Rate(covered, total));
                w.WriteAttributeString("branch-rate", "0");
                w.WriteAttributeString("lines-covered", covered.ToString(CultureInfo.InvariantCulture));
                w.WriteAttributeString("lines-valid", total.ToString(CultureInfo.InvariantCulture));
                w.WriteAttributeString("branches-covered", "0");
                w.WriteAttributeString("branches-valid", "0");
                w.WriteAttributeString("complexity", "0");
                w.WriteAttributeString("version", "1.9");
                w.WriteAttributeString("timestamp", DateTimeOffset.UtcNow.ToUnixTimeSeconds().ToString(CultureInfo.InvariantCulture));
                w.WriteStartElement("packages");
                w.WriteStartElement("package");
                w.WriteAttributeString("name", (module + ".dll").ToLowerInvariant());
                w.WriteAttributeString("line-rate", Rate(covered, total));
                w.WriteAttributeString("branch-rate", "0");
                w.WriteAttributeString("complexity", "0");
                w.WriteStartElement("classes");
                foreach (KeyValuePair<string, Dictionary<int, int>> f in fileLines)
                {
                    w.WriteStartElement("class");
                    w.WriteAttributeString("name", f.Key);
                    w.WriteAttributeString("filename", f.Key);
                    w.WriteAttributeString("line-rate", Rate(CountCovered(f.Value), f.Value.Count));
                    w.WriteAttributeString("branch-rate", "0");
                    w.WriteAttributeString("complexity", "0");
                    w.WriteStartElement("methods");
                    List<FunctionRecord> list;
                    if (methods.TryGetValue(f.Key, out list))
                    {
                        foreach (FunctionRecord r in list)
                        {
                            w.WriteStartElement("method");
                            w.WriteAttributeString("name", r.Name);
                            w.WriteAttributeString("signature", string.Empty);
                            w.WriteAttributeString("line-rate", Rate(r.CoveredLines, r.CoverableLines));
                            w.WriteAttributeString("branch-rate", "0");
                            w.WriteAttributeString("complexity", "0");
                            WriteLines(w, r.Lines);
                            w.WriteEndElement();
                        }
                    }
                    w.WriteEndElement(); // methods
                    WriteLines(w, f.Value);
                    w.WriteEndElement(); // class
                }
                w.WriteEndElement(); // classes
                w.WriteEndElement(); // package
                w.WriteEndElement(); // packages
                w.WriteEndElement(); // coverage
                w.WriteEndDocument();
            }
        }

        private static void WriteLines(XmlWriter w, Dictionary<int, int> lines)
        {
            var numbers = new List<int>(lines.Keys);
            numbers.Sort();
            w.WriteStartElement("lines");
            foreach (int n in numbers)
            {
                w.WriteStartElement("line");
                w.WriteAttributeString("number", n.ToString(CultureInfo.InvariantCulture));
                w.WriteAttributeString("hits", lines[n].ToString(CultureInfo.InvariantCulture));
                w.WriteAttributeString("branch", "false");
                w.WriteEndElement();
            }
            w.WriteEndElement();
        }

        private static string Rate(long covered, long total)
        {
            return (total > 0 ? (double)covered / total : 0).ToString("G17", CultureInfo.InvariantCulture);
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
