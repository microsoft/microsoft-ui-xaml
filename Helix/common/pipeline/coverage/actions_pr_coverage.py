# Copyright (c) Microsoft Corporation. Licensed under the MIT License.
"""Plan, compare and publish Actions-native PR coverage. Artifacts are data only."""

import argparse
import hashlib
import html
import io
import json
import math
import os
from pathlib import Path
import re
import subprocess
import tempfile
import urllib.error
import zipfile

from pr_coverage import Unavailable, compare, parse_diff, source_key
from report_pr_coverage import Api, GITHUB


WORKFLOW = ".github/workflows/pr-code-coverage.yml"
MARKER = "<!-- winui-actions-coverage:v1"
MAX_BYTES = 128 * 1024 * 1024
MODULES = ["Microsoft.ui.xaml", "Microsoft.UI.Xaml.Controls", "Microsoft.UI.Xaml.Controls.Tabular"]
NATIVE = {".cpp", ".c", ".h", ".hpp", ".hxx", ".inl"}
CODE = NATIVE | {".cs", ".py", ".ps1", ".js", ".mjs", ".ts", ".tt"}
SHA = re.compile(r"[0-9a-f]{40}")


def git(*args):
    with tempfile.TemporaryFile() as output:
        subprocess.run(
            ["git", "-c", f"core.hooksPath={os.devnull}", "-c", "core.fsmonitor=false",
             "-c", "core.quotePath=false", *args],
            stdout=output, stderr=subprocess.PIPE, check=True, timeout=300)
        if output.tell() > MAX_BYTES:
            raise Unavailable("Git output exceeds the comparison size limit.")
        output.seek(0)
        return output.read().decode("utf-8")


def fetch_pair(base, head):
    if not SHA.fullmatch(base) or not SHA.fullmatch(head):
        raise Unavailable("Invalid pinned revision.")
    for sha in {base, head}:
        git("fetch", "--quiet", "--depth=1", "--no-tags", "--no-recurse-submodules",
            "https://github.com/microsoft/microsoft-ui-xaml.git", sha)


def changed_files(base, head):
    records = git("diff", "--name-status", "-z", "--find-renames", base, head, "--").split("\0")
    changes, index = [], 0
    while index < len(records) and records[index]:
        status, path = records[index:index + 2]
        index += 2
        old = path if status[0] != "A" else None
        new = path if status[0] != "D" else None
        if status[0] in "RC":
            new = records[index]
            index += 1
        changes.append({"old": old, "new": new})
    return changes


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
                    # The full product suite covers cross-control and cross-module dependencies.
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


def bounded_json(path):
    if path.stat().st_size > MAX_BYTES:
        raise Unavailable("Coverage evidence exceeds the size limit.")
    return json.loads(path.read_text(encoding="utf-8-sig"))


def read_measurement(root, revision, plan, run, attempt):
    directory = root / f"pr-coverage-{revision}"
    result = bounded_json(directory / "result.json")
    expected = dict(schema=2, base=plan["base"], head=plan["head"], revision=revision,
                    sha=plan["base"] if revision == "base" else plan["head"],
                    pr=str(plan["pr"]), run=str(run), attempt=str(attempt),
                    scope="runtime", flavor=plan["flavor"], testSuite=plan["testSuite"])
    if any(result.get(key) != value for key, value in expected.items()):
        raise Unavailable(f"{revision}: measurement provenance/configuration does not match this run.")
    if result.get("status") != "available":
        raise Unavailable(f"{revision}: runtime collection did not complete; see collection diagnostics.")
    if sorted(result.get("modules", [])) != sorted(plan["modules"]):
        raise Unavailable(f"{revision}: required instrumented modules are missing.")
    for key in ("tests", "expectedTests", "passed", "skipped", "failed", "blocked", "notRun"):
        if type(result.get(key)) is not int or result[key] < 0:
            raise Unavailable(f"{revision}: missing verified test completion.")
    if (not result["tests"] or not result["passed"] or result.get("testCompletion") is not True
            or result["expectedTests"] != result["tests"]
            or result["passed"] + result["skipped"] != result["tests"]
            or result.get("testFilter") != ""
            or any(result[k] for k in ("failed", "skipped", "blocked", "notRun"))):
        raise Unavailable(f"{revision}: tests were empty, failed or incomplete.")
    for key in ("image", "osVersion", "coverageTool", "policyHash"):
        if not isinstance(result.get(key), str) or not result[key] or len(result[key]) > 500:
            raise Unavailable(f"{revision}: missing collection configuration ({key}).")
    data = bounded_json(directory / "module-lines.json")
    if set(data) != set(plan["modules"]):
        raise Unavailable(f"{revision}: coverage data does not contain every required module.")
    modules = {}
    for module, records in data.items():
        files = {}
        if not isinstance(records, dict) or not records:
            raise Unavailable(f"{revision}: empty module coverage.")
        for key, covered in records.items():
            path, separator, number = key.rpartition(":")
            if (not separator or not number.isdigit() or int(number) < 1
                    or type(covered) is not bool):
                raise Unavailable(f"{revision}: invalid executable source-line data.")
            path = source_key(path, "")
            if not path.startswith(("dxaml/", "controls/")):
                raise Unavailable(f"{revision}: unexpected production source path.")
            lines = files.setdefault(path, {})
            lines[int(number)] = max(lines.get(int(number), 0), int(covered))
        modules[module] = files
    return result, modules


def comparison(root, plan, run, attempt, tolerance, diff):
    if not math.isfinite(tolerance) or not 0 <= tolerance <= 100:
        raise ValueError("Configure an owner-approved tolerance from 0 to 100 percentage points.")
    if not plan["runtimeRequired"]:
        return {"status": "unavailable" if plan["unsupported"] else "not-applicable",
                "reason": "No supported native runtime changes were identified.",
                "unsupported": plan["unsupported"]}
    before, base_modules = read_measurement(root, "base", plan, run, attempt)
    after, head_modules = read_measurement(root, "head", plan, run, attempt)
    for key in ("image", "osVersion", "coverageTool", "policyHash"):
        if before[key] != after[key]:
            raise Unavailable(f"Target/source collection configuration differs: {key}.")
    result = compare(base_modules, head_modules, parse_diff(diff), tolerance)
    old_files = {p for files in base_modules.values() for p in files}
    new_files = {p for files in head_modules.values() for p in files}
    missing = []
    for change in plan["changes"]:
        for key, measured in (("old", old_files), ("new", new_files)):
            path = change[key]
            if path and source_key(path, "") in plan["nativeChanges"]:
                if source_key(path, "") not in measured:
                    missing.append(f"{key}: {path}")
    result.update(tests={"base": before["tests"], "head": after["tests"]},
                  unsupported=plan["unsupported"], unmeasured=sorted(set(missing)))
    if missing or plan["unsupported"]:
        result["measuredStatus"] = result["status"]
        result["status"] = "unavailable"
        result["reason"] = "Some changed source files have no supported or measured coverage."
    return result


def escape(value):
    return html.escape(re.sub(r"[\x00-\x1f\x7f]", " ", str(value))).replace(
        "|", "&#124;").replace("`", "&#96;").replace("@", "&#64;").replace(
        "[", "\\[").replace("]", "\\]")


def markdown(result, plan, run):
    def percentage(value):
        return "n/a" if value is None else f"{value:.2f}%"
    lines = ["## WinUI PR coverage: " + result["status"], "",
             "**Warning-only; not a merge gate. Native runtime scope, not whole-repository coverage.**",
             f"Target `{plan['base']}`; source `{plan['head']}`.",
             f"[Collection, test logs and full evidence](https://github.com/microsoft/microsoft-ui-xaml/actions/runs/{run})",
             "", f"Modules: {', '.join(escape(m) for m in plan['modules']) or 'none'}.",
             "Scope: full DevTestSuite for the selected modules; executable production lines only."]
    if result.get("reason"):
        lines += ["", escape(result["reason"])]
    if result.get("measuredStatus"):
        lines += ["", "Measured native coverage: **" + result["measuredStatus"] + "**. "
                  "This does not cover the unsupported/unmeasured files listed below."]
    if "metrics" in result:
        lines += ["", f"Tolerance: {result['tolerance']:g} percentage points.",
                  f"Passed tests: target {result['tests']['base']}; source {result['tests']['head']}.",
                  "", "| Scope | Target (covered/total) | Source (covered/total) | Delta (pp) |",
                  "|---|---:|---:|---:|"]
        for row in result["metrics"][:40] + result["files"][:40]:
            old, new = row["baseline"], row["candidate"]
            delta = "n/a" if row["delta"] is None else f"{row['delta']:+.2f}"
            lines.append(f"| {escape(row['name'])} | {percentage(old['percent'])} "
                         f"({old['covered']}/{old['total']}) | {percentage(new['percent'])} "
                         f"({new['covered']}/{new['total']}) | {delta} |")
        changed = result["changedLines"]
        lines += ["", f"Added/modified executable lines: {changed['covered']}/{changed['total']} "
                  f"({percentage(changed['percent'])}).",
                  "Zero executable lines means n/a, not 100%. "
                  "Coverage movement uses exact target/source revisions, not a synthetic merge."]
    for key, label in (("unsupported", "Unsupported changed code"), ("unmeasured", "Unmeasured native changes")):
        if result.get(key):
            lines += ["", f"**{label} (not credited as covered):**"]
            lines += ["- " + escape(p) for p in result[key][:30]]
    lines += ["", "Full file metrics are in the comparison artifact. Failed, missing or incompatible "
              "collection is unavailable; it never falls back to the small AssociativeStorage proof."]
    return "\n".join(lines)


def snapshot_json(archive_bytes, names):
    if len(archive_bytes) > MAX_BYTES:
        raise Unavailable("Compressed artifact exceeds the size limit.")
    with zipfile.ZipFile(io.BytesIO(archive_bytes)) as archive:
        entries = archive.infolist()
        if (len(entries) > 10 or sum(e.file_size for e in entries) > MAX_BYTES
                or len({e.filename for e in entries}) != len(entries)):
            raise Unavailable("Invalid or oversized coverage artifact.")
        available = {e.filename for e in entries}
        if not set(names) <= available:
            raise Unavailable("Coverage artifact is incomplete.")
        return {name: json.loads(archive.read(name).decode("utf-8-sig")) for name in names}


def current_pull(gh, number, plan):
    pull = gh.get(f"pulls/{number}")
    return (pull["state"] == "open" and pull["base"]["sha"] == plan["base"]
            and pull["head"]["sha"] == plan["head"])


def publish(gh, number, plan, result, run, attempt):
    if not current_pull(gh, number, plan):
        return "stale"
    existing = [c for c in gh.github_pages(f"issues/{number}/comments")
                if c["user"]["login"] == "github-actions[bot]" and c["user"]["type"] == "Bot"
                and c["body"].startswith(MARKER)]
    if len(existing) > 1:
        raise Unavailable("Multiple bot-owned coverage comments require reconciliation.")
    existing = existing[0] if existing else None
    if existing:
        match = re.match(re.escape(MARKER) + r" run=(\d+) attempt=(\d+) ", existing["body"])
        if not match:
            raise Unavailable("Existing coverage marker is malformed.")
        if tuple(map(int, match.groups())) > (int(run), int(attempt)):
            return "superseded"
    summary = markdown(result, plan, run)
    external_id = f"winui-actions-coverage/{run}/{attempt}"
    checks, page = [], 1
    while True:
        batch = gh.get(f"commits/{plan['head']}/check-runs?check_name=WinUI%20PR%20coverage"
                       f"&per_page=100&page={page}")["check_runs"]
        checks.extend(batch)
        if len(batch) < 100:
            break
        page += 1
    previous = next((c for c in checks if c["external_id"] == external_id
                     and c["app"]["slug"] == "github-actions"), None)
    if not current_pull(gh, number, plan):
        return "stale"
    check = dict(name="WinUI PR coverage", status="completed", conclusion="neutral",
                 external_id=external_id,
                 details_url=f"https://github.com/microsoft/microsoft-ui-xaml/actions/runs/{run}",
                 output=dict(title="Coverage " + result["status"] + " (warning-only)", summary=summary))
    if previous:
        gh.request(f"check-runs/{previous['id']}", "PATCH", check)
    else:
        gh.request("check-runs", "POST", dict(check, head_sha=plan["head"]))
    if not current_pull(gh, number, plan):
        return "stale"
    digest = hashlib.sha256(summary.encode()).hexdigest()
    body = (f"{MARKER} run={run} attempt={attempt} digest={digest} -->\n" + summary)
    if existing and existing["body"] == body:
        return "unchanged"
    gh.request(f"issues/comments/{existing['id']}" if existing else f"issues/{number}/comments",
               "PATCH" if existing else "POST", {"body": body})
    return "published"


def unavailable_without_plan(gh, run, attempt):
    associated = list(gh.github_pages(f"commits/{run['head_sha']}/pulls"))
    candidates = [p for p in associated if p["state"] == "open"
                  and p["head"]["sha"] == run["head_sha"]
                  and p["base"]["repo"]["full_name"] == "microsoft/microsoft-ui-xaml"
                  and p["head"]["repo"]["full_name"] == run["head_repository"]["full_name"]]
    if len(candidates) != 1:
        raise Unavailable("Cannot unambiguously associate missing coverage evidence with a current PR.")
    pull = gh.get(f"pulls/{candidates[0]['number']}")
    if pull["state"] != "open" or pull["head"]["sha"] != run["head_sha"]:
        return "stale"
    plan = dict(base=pull["base"]["sha"], head=pull["head"]["sha"], modules=[])
    result = dict(status="unavailable", reason="The collection plan is missing, expired or malformed. "
                  "No coverage comparison was accepted; inspect the producer jobs.")
    return publish(gh, pull["number"], plan, result, str(run["id"]), str(attempt))


def report(gh, run_id, attempt, tolerance):
    run = gh.get(f"actions/runs/{run_id}/attempts/{attempt}")
    workflow = gh.get(f"actions/workflows/{WORKFLOW.rsplit('/', 1)[1]}")
    if (run["event"] != "pull_request" or run["status"] != "completed"
            or run["workflow_id"] != workflow["id"]
            or run["repository"]["full_name"] != "microsoft/microsoft-ui-xaml"):
        raise Unavailable("Run is not a completed PR coverage workflow from this repository.")
    artifacts, page = [], 1
    while True:
        batch = gh.get(f"actions/runs/{run_id}/artifacts?per_page=100&page={page}")["artifacts"]
        artifacts.extend(batch)
        if len(batch) < 100:
            break
        page += 1

    def artifact(name, names):
        matches = [a for a in artifacts if a["name"] == name and not a["expired"]]
        if len(matches) != 1:
            raise Unavailable(f"Missing, expired or ambiguous {name} artifact.")
        data = gh.request(f"actions/artifacts/{matches[0]['id']}/zip", raw=True)[0]
        return snapshot_json(data, names)

    try:
        plan = artifact(f"pr-coverage-plan-{attempt}", ["plan.json"])["plan.json"]
    except urllib.error.HTTPError:
        raise
    except (Unavailable, ValueError, KeyError, TypeError, zipfile.BadZipFile):
        return unavailable_without_plan(gh, run, attempt)
    if not isinstance(plan, dict):
        return unavailable_without_plan(gh, run, attempt)
    number = plan.get("pr")
    if (type(number) is not int or number < 1 or plan.get("run") != str(run_id)
            or plan.get("attempt") != str(attempt) or plan.get("schema") != 2
            or not all(isinstance(plan.get(key), str) and SHA.fullmatch(plan[key])
                       for key in ("base", "head"))
            or plan["head"] != run["head_sha"]):
        return unavailable_without_plan(gh, run, attempt)
    if run.get("pull_requests") and not any(p["number"] == number for p in run["pull_requests"]):
        return unavailable_without_plan(gh, run, attempt)
    pull = gh.get(f"pulls/{number}")
    if run["head_repository"]["full_name"] != pull["head"]["repo"]["full_name"]:
        raise Unavailable("Run repository does not match the PR source.")
    if not current_pull(gh, number, plan):
        return "stale"
    fetch_pair(plan["base"], plan["head"])
    trusted_plan = plan_changes(changed_files(plan["base"], plan["head"]))
    trusted_plan.update({key: plan[key] for key in ("pr", "base", "head", "run", "attempt")})
    if trusted_plan != plan:
        return unavailable_without_plan(gh, run, attempt)
    try:
        if tolerance is None or tolerance == "":
            raise Unavailable("Configure owner-approved repository variable WINUI_COVERAGE_TOLERANCE_PP.")
        value = float(tolerance)
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            if plan["runtimeRequired"]:
                if run["conclusion"] != "success":
                    raise Unavailable("The runtime coverage workflow did not succeed; inspect failed jobs.")
                for revision in ("base", "head"):
                    name = f"pr-coverage-{revision}"
                    data = artifact(f"{name}-{attempt}", ["result.json", "module-lines.json"])
                    (root / name).mkdir()
                    for filename, body in data.items():
                        (root / name / filename).write_text(json.dumps(body), encoding="utf-8")
            diff = git("diff", "--no-ext-diff", "--no-textconv", "--find-renames", "--unified=0",
                       plan["base"], plan["head"], "--")
            result = comparison(root, plan, str(run_id), str(attempt), value, diff)
    except urllib.error.HTTPError:
        raise
    except (Unavailable, ValueError, OSError, KeyError, TypeError, zipfile.BadZipFile) as error:
        result = {"status": "unavailable", "reason": str(error)}
    return publish(gh, number, plan, result, str(run_id), str(attempt))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("operation", choices=("plan", "compare", "report"))
    parser.add_argument("--root", type=Path, default=Path("evidence"))
    args = parser.parse_args()
    if os.environ.get("GITHUB_REPOSITORY") != "microsoft/microsoft-ui-xaml":
        raise RuntimeError("Unexpected coverage repository.")
    if args.operation == "report":
        if (os.environ.get("GITHUB_EVENT_NAME") != "workflow_run"
                or os.environ.get("GITHUB_REF") != "refs/heads/main"):
            raise RuntimeError("Only a trusted default-branch workflow_run may publish coverage.")
        event = json.loads(Path(os.environ["GITHUB_EVENT_PATH"]).read_text())
        run = event["workflow_run"]
        print(report(Api(GITHUB, os.environ["GITHUB_TOKEN"]), run["id"], run["run_attempt"],
                     os.environ.get("COVERAGE_TOLERANCE_PP")))
        return
    base, head = os.environ["BASE_SHA"], os.environ["HEAD_SHA"]
    run, attempt, number = (os.environ["GITHUB_RUN_ID"], os.environ["GITHUB_RUN_ATTEMPT"],
                            os.environ["PR_NUMBER"])
    if not number.isdigit() or not run.isdigit() or not attempt.isdigit():
        raise ValueError("Invalid run/PR identity.")
    fetch_pair(base, head)
    plan = plan_changes(changed_files(base, head))
    plan.update(pr=int(number), base=base, head=head, run=run, attempt=attempt)
    args.root.mkdir(parents=True, exist_ok=True)
    if args.operation == "plan":
        (args.root / "plan.json").write_text(json.dumps(plan, indent=2), encoding="utf-8")
        with open(os.environ["GITHUB_OUTPUT"], "a", encoding="utf-8") as output:
            output.write(f"runtime={str(plan['runtimeRequired']).lower()}\n")
            output.write("modules=" + ",".join(plan["modules"]) + "\n")
        return
    try:
        tolerance = os.environ.get("COVERAGE_TOLERANCE_PP")
        if not tolerance:
            raise Unavailable("Configure owner-approved WINUI_COVERAGE_TOLERANCE_PP repository variable.")
        collection = os.environ.get("COVERAGE_COLLECTION_RESULT")
        if plan["runtimeRequired"] and collection not in (None, "success"):
            raise Unavailable(f"Runtime coverage collection ended with '{collection}'; "
                              "coverage was not measured. Inspect the producer jobs and diagnostics.")
        diff = git("diff", "--no-ext-diff", "--no-textconv", "--find-renames", "--unified=0",
                   base, head, "--")
        result = comparison(args.root, plan, run, attempt, float(tolerance), diff)
    except (Unavailable, ValueError, OSError, KeyError, TypeError) as error:
        result = {"status": "unavailable", "reason": str(error)}
    (args.root / "comparison.json").write_text(json.dumps(result, indent=2), encoding="utf-8")
    summary = markdown(result, plan, run)
    (args.root / "comparison.md").write_text(summary, encoding="utf-8")
    with open(os.environ["GITHUB_STEP_SUMMARY"], "a", encoding="utf-8") as output:
        output.write(summary)


if __name__ == "__main__":
    main()
