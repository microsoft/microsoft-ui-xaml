# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License.
"""Coverage comparison. Only corrected, real-source-path Cobertura is accepted."""

import ast
import html
import io
import math
from pathlib import Path
import re
import xml.etree.ElementTree as ET


MODULES = ["Microsoft.ui.xaml", "Microsoft.UI.Xaml.Controls", "Microsoft.UI.Xaml.Controls.Tabular"]
NATIVE = {".cpp", ".c", ".h", ".hpp", ".hxx", ".inl"}
CODE = NATIVE | {".cs", ".py", ".ps1", ".js", ".mjs", ".ts", ".tt"}


class Unavailable(ValueError):
    """The evidence cannot support a coverage decision."""


def validate_snapshot(snapshot, build, timeline, test_runs):
    if snapshot.get("schema") != 1:
        raise Unavailable("Unsupported or missing snapshot schema.")
    if build["result"] != "succeeded":
        raise Unavailable("Coverage build did not succeed; partial coverage is not comparable.")
    for key, expected in (
        ("buildId", str(build["id"])),
        ("definitionId", str(build["definition"]["id"])),
        ("commit", build["sourceVersion"]),
        ("branch", build["sourceBranch"]),
        ("repository", "microsoft/microsoft-ui-xaml"),
    ):
        if str(snapshot.get(key)) != expected:
            raise Unavailable(f"Snapshot {key} does not match the Azure build.")
    config = snapshot["configuration"]
    if (config["flavor"], config["os"], config["suite"], config["slices"]) != (
        "x86chk", "Win10-RS5", "DevTestSuite", 20
    ):
        raise Unavailable("Unexpected collection configuration.")
    if sorted(config["modules"]) != sorted(MODULES):
        raise Unavailable("Required instrumented modules are missing.")
    if config["taefQuery"] or config["multiplier"] != "1" or config["runIgnored"] != "0":
        raise Unavailable("Custom test selection is not a full coverage pass.")
    jobs = {r["id"]: r for r in timeline["records"] if r["type"] == "Job"}

    def successful_job(job_id, attempt):
        job = jobs.get(job_id, {})
        if job.get("result") != "succeeded" or job.get("attempt") != attempt:
            raise Unavailable("Receipt is not from the latest successful job attempt.")

    successful_job(snapshot["mergeJobId"], snapshot["mergeAttempt"])
    receipts = {}
    for receipt in snapshot["receipts"]:
        number = receipt["slice"]
        if number not in receipts or receipt["attempt"] > receipts[number]["attempt"]:
            receipts[number] = receipt
        elif receipt["attempt"] == receipts[number]["attempt"] and receipt != receipts[number]:
            raise Unavailable("Conflicting receipts for the same slice attempt.")
    if set(receipts) != set(range(1, config["slices"] + 1)):
        raise Unavailable("Missing coverage slice receipts.")
    versions, work_items, job_ids = set(), set(), set()
    for number, receipt in receipts.items():
        if (str(receipt["buildId"]) != str(build["id"])
                or receipt["slices"] != config["slices"]
                or not receipt["completed"] or receipt["errors"]):
            raise Unavailable(f"Slice {number} did not complete coverage collection.")
        successful_job(receipt["jobId"], receipt["attempt"])
        if receipt["jobId"] in job_ids:
            raise Unavailable("One job cannot supply multiple slice receipts.")
        job_ids.add(receipt["jobId"])
        assigned = receipt["workItems"]
        if not assigned:
            continue
        if set(assigned) & work_items or len(set(assigned)) != len(assigned):
            raise Unavailable("A work item was counted more than once.")
        work_items.update(assigned)
        if sorted(receipt["modules"]) != sorted(config["modules"]) or not receipt["toolVersion"]:
            raise Unavailable(f"Slice {number} is missing a required collector.")
        versions.add((receipt["toolVersion"], receipt["osVersion"]))
        name = f"DevTestSuiteWin10-RS5x86chk{number}"
        runs = [r for r in test_runs if r["name"] == name]
        if not runs:
            raise Unavailable(f"Slice {number} has no published tests.")
        run = max(runs, key=lambda r: int(r["id"]))
        if (run["state"] != "Completed" or run["totalTests"] <= 0
                or run.get("incompleteTests", 0) or run.get("unanalyzedTests", 0)
                or run.get("passedTests", 0) + run.get("notApplicableTests", 0) != run["totalTests"]):
            raise Unavailable(f"Slice {number} has failed, incomplete or empty tests.")
    if not work_items or len(versions) != 1:
        raise Unavailable("Empty pass or inconsistent OS/coverage tool versions.")
    return next(iter(versions))


def source_key(path, source_root):
    path = path.replace("\\", "/")
    root = source_root.replace("\\", "/").rstrip("/") + "/"
    if source_root and path.lower().startswith(root.lower()):
        path = path[len(root):]
    else:
        path = re.sub(r"^[A-Za-z]:/(?:__w|a|_work)/\d+/s/", "", path)
    if path.startswith("/") or re.match(r"^[A-Za-z]:", path) or ".." in path.split("/"):
        raise Unavailable(f"Source path is not repository-relative: {path}")
    return path.lower()


def plan_changes(changes):
    modules, unsupported, native = set(), set(), set()
    infrastructure = False
    for change in changes:
        for path in (change["old"], change["new"]):
            if not path:
                continue
            lower = source_key(path, "")
            extension = Path(lower).suffix
            test_code = any(part in {"test", "tests", "unittests", "apitests", "interactiontests"}
                            or part.endswith("tests") for part in lower.split("/")[:-1])
            if (lower.startswith("helix/common/pipeline/coverage/")
                    or lower.startswith(".github/scripts/measure-native-coverage")
                    or lower.startswith(".github/workflows/pr-code-coverage")
                    or lower.startswith("build/azurepipelinestemplates/")):
                infrastructure = True
            if lower.startswith(("controls/", "dxaml/")):
                if extension in NATIVE and not test_code:
                    native.add(lower)
                elif extension in CODE - NATIVE and not test_code:
                    unsupported.add(lower)
                if lower.startswith("controls/"):
                    modules.update(MODULES)
                else:
                    modules.update(MODULES[:2])
            elif extension in CODE:
                unsupported.add(lower)
            elif lower.endswith((".props", ".targets", ".sln", ".proj", ".vcxproj")):
                modules.update(MODULES)
    if infrastructure:
        modules.update(MODULES)
    return {
        "schema": 2, "modules": [m for m in MODULES if m in modules],
        "nativeChanges": sorted(native), "unsupported": sorted(unsupported),
        "changes": changes, "runtimeRequired": bool(modules),
        "testSuite": "DevTestSuite", "flavor": "x86chk",
    }


def apply_change_scope(result, plan, baseline, candidate):
    old_files = {p for files in baseline.values() for p in files}
    new_files = {p for files in candidate.values() for p in files}
    missing = []
    for change in plan["changes"]:
        for key, measured in (("old", old_files), ("new", new_files)):
            path = change[key]
            if path and source_key(path, "") in plan["nativeChanges"]:
                if source_key(path, "") not in measured:
                    missing.append(f"{key}: {path}")
    result.update(unsupported=plan["unsupported"], unmeasured=sorted(set(missing)))
    if missing or plan["unsupported"]:
        result["measuredStatus"] = result["status"]
        result["status"] = "unavailable"
        result["reason"] = "Some changed source files have no supported or measured coverage."
    return result


def read_lines(xml_bytes, source_root):
    files = {}
    for _, node in ET.iterparse(io.BytesIO(xml_bytes), events=("end",)):
        if node.tag != "class":
            continue
        path = source_key(node.attrib["filename"], source_root)
        lines = files.setdefault(path, {})
        for line in node.findall("./lines/line"):
            number, hits = int(line.attrib["number"]), int(line.attrib["hits"])
            if number <= 0 or hits < 0:
                raise Unavailable("Invalid executable line record.")
            lines[number] = max(lines.get(number, 0), hits)
        node.clear()
    if not any(files.values()):
        raise Unavailable("Required module contains no executable lines.")
    return files


def union_files(modules):
    combined = {}
    for files in modules.values():
        for path, lines in files.items():
            target = combined.setdefault(path, {})
            for number, hits in lines.items():
                target[number] = max(target.get(number, 0), hits)
    return combined


def counts(files):
    total = sum(len(lines) for lines in files.values())
    covered = sum(sum(hits > 0 for hits in lines.values()) for lines in files.values())
    return {"covered": covered, "total": total, "percent": 100 * covered / total if total else None}


def metric(label, before, after, tolerance):
    old, new = counts(before), counts(after)
    delta = None if old["percent"] is None or new["percent"] is None else new["percent"] - old["percent"]
    return {"name": label, "baseline": old, "candidate": new, "delta": delta,
            "regressed": delta is not None and delta < -tolerance - 1e-10}


def parse_diff(text):
    """Return old/new paths and added candidate line numbers; never compare shifted line IDs."""
    changes, current, next_line, in_hunk = [], None, 0, False

    def path(value):
        value = value.split("\t", 1)[0]
        if value.startswith('"'):
            value = ast.literal_eval(value)
        return None if value == "/dev/null" else source_key(value[2:], "")

    for line in text.splitlines():
        if line.startswith("diff --git "):
            current = {"old": None, "new": None, "added": set()}
            changes.append(current)
            in_hunk = False
        elif current is not None:
            if line.startswith("@@ "):
                match = re.match(r"@@ -\d+(?:,\d+)? \+(\d+)(?:,\d+)? @@", line)
                if not match:
                    raise Unavailable("Unsupported diff hunk.")
                next_line, in_hunk = int(match[1]), True
            elif in_hunk:
                if line.startswith("+"):
                    current["added"].add(next_line)
                    next_line += 1
                elif line.startswith(" "):
                    next_line += 1
            elif line.startswith("--- "):
                current["old"] = path(line[4:])
            elif line.startswith("+++ "):
                current["new"] = path(line[4:])
            elif line.startswith("rename from "):
                value = line[len("rename from "):]
                current["old"] = source_key(ast.literal_eval(value) if value.startswith('"') else value, "")
            elif line.startswith("rename to "):
                value = line[len("rename to "):]
                current["new"] = source_key(ast.literal_eval(value) if value.startswith('"') else value, "")
    return changes


def component(path):
    parts = path.split("/")
    if parts[:2] == ["controls", "dev"] and len(parts) > 2:
        return "/".join(parts[:3])
    return "/".join(parts[:3])


def compare(baseline, candidate, changes, tolerance):
    if not math.isfinite(tolerance) or not 0 <= tolerance <= 100:
        raise ValueError("Tolerance must be a finite percentage-point value between 0 and 100.")
    rows = [metric(name, baseline[name], candidate[name], tolerance) for name in sorted(baseline)]
    old, new = union_files(baseline), union_files(candidate)
    rows.insert(0, metric("Combined", old, new, tolerance))
    changed_lines, file_rows, affected = {}, [], set()
    for change in changes:
        before, after = change["old"], change["new"]
        if before in old or after in new:
            file_rows.append(metric(after or before,
                                    {before: old[before]} if before in old else {},
                                    {after: new[after]} if after in new else {}, tolerance))
            affected.update(component(p) for p in (before, after) if p)
        if after in new:
            changed_lines[after] = {n: hits for n, hits in new[after].items() if n in change["added"]}
    for area in sorted(affected):
        rows.append(metric(area,
                           {p: v for p, v in old.items() if component(p) == area},
                           {p: v for p, v in new.items() if component(p) == area}, tolerance))
    return {"status": "regressed" if any(r["regressed"] for r in rows) else "no-regression",
            "tolerance": tolerance, "metrics": rows, "files": file_rows,
            "changedLines": counts(changed_lines)}


def escape(value):
    return html.escape(re.sub(r"[\x00-\x1f\x7f]", " ", str(value))).replace(
        "|", "&#124;").replace("`", "&#96;").replace("@", "&#64;").replace(
        "[", "\\[").replace("]", "\\]")


def render(result, baseline_sha, candidate_sha, head_sha, run_url):
    def percentage(value):
        return "n/a" if value is None else f"{value:.2f}%"

    lines = ["## WinUI PR coverage: " + result["status"],
             "", f"[Azure coverage run]({run_url})",
             f"Baseline `{baseline_sha}`; candidate `{candidate_sha}`; PR head `{head_sha}`.",
             "", "**Warning-only. This report does not block merging.**"]
    if result.get("reportUrl"):
        lines.extend(["", f"[Full comparison artifacts]({result['reportUrl']})"])
    if result.get("baselineUrl"):
        lines.extend(["", f"[Exact-base coverage run]({result['baselineUrl']})"])
    if result["status"] == "unavailable":
        lines.extend(["", escape(result["reason"])])
        for key, label in (("unsupported", "Unsupported changed code"), ("unmeasured", "Unmeasured native changes")):
            if result.get(key):
                paths = ", ".join(escape(path) for path in result[key][:30])
                lines.extend(["", f"**{label}:** {paths}"])
    else:
        lines.extend(["", f"Regression tolerance: {result['tolerance']:g} percentage points.",
                      "", "| Scope | Baseline | Candidate | Delta (pp) |",
                      "|---|---:|---:|---:|"])
        for row in result["metrics"][:30] + result["files"][:30]:
            old, new = row["baseline"], row["candidate"]
            name = escape(row["name"])
            delta = "n/a" if row["delta"] is None else f"{row['delta']:+.2f}"
            lines.append(f"| {name} | {percentage(old['percent'])} ({old['covered']}/{old['total']})"
                         f" | {percentage(new['percent'])} ({new['covered']}/{new['total']}) | {delta} |")
        changed = result["changedLines"]
        lines.extend(["", f"Added/modified executable lines: {changed['covered']}/{changed['total']}"
                      f" ({percentage(changed['percent'])}).",
                      "Generated/uninstrumented/non-executable lines are not included. "
                      "Full file details are in the reporter artifact."])
    return "\n".join(lines)
