# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License.

import copy
import io
import json
import os
from pathlib import Path
import subprocess
import tempfile
import unittest
from unittest.mock import patch
import zipfile

from pr_coverage import (Unavailable, compare, parse_diff, read_lines, render,
                         source_key, union_files, validate_snapshot)
from report_pr_coverage import Api, MARKER, already_reported, decision, load_snapshot, report


MODULES = ["Microsoft.UI.Xaml.Controls", "Microsoft.UI.Xaml.Controls.Tabular", "Microsoft.ui.xaml"]


def fixture():
    config = {"flavor": "x86chk", "os": "Win10-RS5", "suite": "DevTestSuite",
              "slices": 20, "modules": MODULES, "policy": {"repair": "hash"},
              "taefQuery": "", "multiplier": "1", "runIgnored": "0"}
    snapshot = {"schema": 1, "buildId": "123", "definitionId": "42", "commit": "a" * 40,
                "parents": ["b" * 40, "c" * 40], "branch": "refs/pull/1/merge",
                "repository": "microsoft/microsoft-ui-xaml", "configuration": config,
                "mergeJobId": "merge", "mergeAttempt": 1, "receipts": []}
    jobs = [{"id": "merge", "type": "Job", "result": "succeeded", "attempt": 1}]
    runs = []
    for number in range(1, 21):
        snapshot["receipts"].append({
            "buildId": "123", "jobId": str(number), "slice": number, "slices": 20,
            "attempt": 1, "workItems": [f"work-{number}"], "completed": True,
            "errors": [], "modules": MODULES, "toolVersion": "18.0", "osVersion": "10.0.17763.1"})
        jobs.append({"id": str(number), "type": "Job", "result": "succeeded", "attempt": 1})
        runs.append({"id": number, "name": f"DevTestSuiteWin10-RS5x86chk{number}",
                     "state": "Completed", "totalTests": 10, "passedTests": 10})
    build = {"id": 123, "definition": {"id": 42}, "sourceVersion": "a" * 40,
             "sourceBranch": "refs/pull/1/merge", "result": "succeeded"}
    return snapshot, build, {"records": jobs}, runs


class CoverageComparisonTests(unittest.TestCase):
    @unittest.skipUnless(os.name == "nt", "Snapshot producer uses Windows PowerShell")
    def test_powershell_snapshot_and_azure_zip_round_trip(self):
        root = Path(__file__).resolve().parents[4]
        snapshot, build, timeline, runs = fixture()
        build["uri"] = "vstfs:///Build/Build/123"
        with tempfile.TemporaryDirectory(prefix="WinUI-Coverage-") as directory:
            temp = Path(directory)
            for name in ("reports", "receipts", "snapshot"):
                (temp / name).mkdir()
            for receipt in snapshot["receipts"]:
                (temp / "receipts" / str(receipt["slice"])).mkdir()
                (temp / "receipts" / str(receipt["slice"]) / "receipt.json").write_text(json.dumps(receipt))
            for module in MODULES:
                (temp / "reports" / module).mkdir()
                (temp / "reports" / module / "corrected.cobertura.xml").write_text(
                    '<coverage><class filename="controls/dev/Thing/a.cpp">'
                    '<lines><line number="1" hits="1"/></lines></class></coverage>')
            env = dict(os.environ, BUILD_SOURCESDIRECTORY=str(root), BUILD_BUILDID="123",
                       SYSTEM_DEFINITIONID="42", SYSTEM_JOBID="merge", SYSTEM_JOBATTEMPT="1",
                       BUILD_SOURCEBRANCH=build["sourceBranch"], BUILD_REPOSITORY_NAME="microsoft/microsoft-ui-xaml",
                       COVERAGE_TAEF_QUERY="", COVERAGE_TEST_MULTIPLIER="1", COVERAGE_RUN_IGNORED="0",
                       COVERAGE_FIXTURE=str(temp),
                       COVERAGE_EXPORTER=str(Path(__file__).with_name("New-CoverageSnapshot.ps1")))
            # A pwsh caller's module path can hide Windows PowerShell's inbox modules.
            env.pop("PSMODULEPATH", None)
            command = ("& $env:COVERAGE_EXPORTER -ReportDir \"$env:COVERAGE_FIXTURE\\reports\" "
                       "-ReceiptDir \"$env:COVERAGE_FIXTURE\\receipts\" "
                       "-OutputDir \"$env:COVERAGE_FIXTURE\\snapshot\" "
                       "-Modules @('Microsoft.ui.xaml','Microsoft.UI.Xaml.Controls','Microsoft.UI.Xaml.Controls.Tabular')")
            process = subprocess.run(["powershell.exe", "-NoProfile", "-NonInteractive", "-Command", command],
                                     env=env, capture_output=True, text=True, timeout=60)
            self.assertEqual(process.returncode, 0, process.stdout + process.stderr)
            manifest = json.loads((temp / "snapshot" / "snapshot.json").read_text(encoding="utf-8-sig"))
            self.assertEqual(len(manifest["receipts"]), 20)
            self.assertIsInstance(manifest["parents"], list)
            self.assertIsInstance(manifest["receipts"][0]["workItems"], list)
            build["sourceVersion"] = manifest["commit"]
            payload = io.BytesIO()
            with zipfile.ZipFile(payload, "w") as archive:
                for path in (temp / "snapshot").rglob("*"):
                    if path.is_file():
                        archive.write(path, "PRCoverage_1/" + path.relative_to(temp / "snapshot").as_posix())

        class FakeAzure:
            def get(self, path):
                if "/artifacts?" in path:
                    return {"value": [{"name": "PRCoverage_1", "resource": {"downloadUrl": "snapshot.zip"}}]}
                return timeline

            def values(self, path):
                return iter(runs)

            def request(self, path, raw):
                return payload.getvalue(), {}

        loaded, versions, lines = load_snapshot(FakeAzure(), build)
        self.assertEqual(loaded, manifest)
        self.assertEqual(versions, ("18.0", "10.0.17763.1"))
        self.assertEqual(union_files(lines), {"controls/dev/thing/a.cpp": {1: 1}})

    def test_corrected_lines_dedup_and_root_normalization(self):
        xml = b"""<coverage><packages><package><classes>
          <class filename="C:\\__w\\1\\s\\controls\\dev\\Thing\\a.cpp">
            <lines><line number="4" hits="0"/><line number="5" hits="0"/></lines></class>
          <class filename="C:\\__w\\1\\s\\controls\\dev\\Thing\\a.cpp">
            <lines><line number="4" hits="1"/></lines></class>
          </classes></package></packages></coverage>"""
        lines = read_lines(xml, r"C:\__w\1\s")
        self.assertEqual(lines, {"controls/dev/thing/a.cpp": {4: 1, 5: 0}})
        self.assertEqual(source_key(r"D:\a\2\s\controls\dev\Thing\a.cpp", r"D:\a\2\s"),
                         next(iter(lines)))
        with self.assertRaises(Unavailable):
            source_key(r"C:\unknown\a.cpp", r"D:\repo")
        with self.assertRaises(Unavailable):
            read_lines(b"<coverage/>", r"C:\repo")

    def test_weighted_totals_regression_and_boundary(self):
        old = {"M": {"a.cpp": {1: 1}, "b.cpp": {i: 0 for i in range(1, 100)}}}
        new = copy.deepcopy(old)
        new["M"]["a.cpp"][1] = 0
        self.assertEqual(compare(old, new, [], 0.99)["status"], "regressed")
        result = compare(old, new, [], 1.0)
        self.assertEqual(result["status"], "no-regression")
        self.assertEqual(result["metrics"][0]["baseline"]["percent"], 1.0)
        self.assertEqual(compare(old, old, [], 0)["status"], "no-regression")
        self.assertEqual(compare(new, old, [], 0)["status"], "no-regression")

    def test_invalid_tolerance(self):
        for tolerance in (-1, 101, float("nan"), float("inf")):
            with self.subTest(tolerance=tolerance), self.assertRaises(ValueError):
                compare({}, {}, [], tolerance)

    def test_changed_lines_use_candidate_hunks_not_old_line_numbers(self):
        patch_text = """diff --git a/controls/dev/A/a.cpp b/controls/dev/A/a.cpp
--- a/controls/dev/A/a.cpp
+++ b/controls/dev/A/a.cpp
@@ -3,0 +4,2 @@
+Added();
+AlsoAdded();
@@ -20 +22 @@
-Old();
+New();
"""
        changes = parse_diff(patch_text)
        old = {"M": {"controls/dev/a/a.cpp": {3: 1, 20: 1}}}
        new = {"M": {"controls/dev/a/a.cpp": {3: 1, 4: 0, 5: 1, 22: 0}}}
        result = compare(old, new, changes, 0)
        self.assertEqual(result["changedLines"], {"total": 3, "covered": 1, "percent": 100 / 3})
        self.assertTrue(any(row["name"] == "controls/dev/a" and row["regressed"] for row in result["metrics"]))

    def test_new_deleted_renamed_and_nonexecutable_files(self):
        patch_text = """diff --git a/old.cpp b/new.cpp
similarity index 100%
rename from old.cpp
rename to new.cpp
diff --git a/add.cpp b/add.cpp
--- /dev/null
+++ b/add.cpp
@@ -0,0 +1 @@
+New();
diff --git a/delete.cpp b/delete.cpp
--- a/delete.cpp
+++ /dev/null
@@ -1 +0,0 @@
-Old();
diff --git a/README.md b/README.md
--- a/README.md
+++ b/README.md
@@ -0,0 +1 @@
+Text.
"""
        result = compare({"M": {"old.cpp": {1: 1}, "delete.cpp": {1: 0}}},
                         {"M": {"new.cpp": {1: 1}, "add.cpp": {1: 0}}},
                         parse_diff(patch_text), 0)
        self.assertEqual(result["changedLines"]["total"], 1)
        self.assertEqual(len(result["files"]), 3)
        self.assertIsNone(compare({"M": {}}, {"M": {}}, [], 0)["changedLines"]["percent"])

    def test_patch_contents_that_resemble_file_headers_are_not_headers(self):
        changes = parse_diff('diff --git "a/a b.cpp" "b/a b.cpp"\n'
                             '--- "a/a b.cpp"\n+++ "b/a b.cpp"\n'
                             '@@ -1 +1 @@\n--- removed;\n+++ added;\n')
        self.assertEqual(changes[0], {"old": "a b.cpp", "new": "a b.cpp", "added": {1}})

    def test_combined_headers_not_counted_per_module(self):
        self.assertEqual(union_files({"A": {"h.h": {1: 0}}, "B": {"h.h": {1: 1}}}),
                         {"h.h": {1: 1}})

    def test_snapshot_validity_and_empty_shard(self):
        args = fixture()
        self.assertEqual(validate_snapshot(*args), ("18.0", "10.0.17763.1"))
        args[0]["receipts"][0].update(workItems=[], modules=[], toolVersion="")
        self.assertEqual(validate_snapshot(*args), ("18.0", "10.0.17763.1"))

    def test_incomplete_measurements_are_unavailable(self):
        mutations = [
            lambda s, b, t, r: b.update(result="failed"),
            lambda s, b, t, r: s.update(commit="wrong"),
            lambda s, b, t, r: s["receipts"].pop(),
            lambda s, b, t, r: s["receipts"][0].update(errors=["collector shutdown failed"]),
            lambda s, b, t, r: s["receipts"][0].update(completed=False),
            lambda s, b, t, r: s["receipts"][0].update(modules=MODULES[:1]),
            lambda s, b, t, r: s["configuration"].update(modules=MODULES[:2]),
            lambda s, b, t, r: s["receipts"][0].update(toolVersion="different"),
            lambda s, b, t, r: s["receipts"][0].update(workItems=["work-2"]),
            lambda s, b, t, r: t["records"][1].update(attempt=2),
            lambda s, b, t, r: r[0].update(totalTests=0, passedTests=0),
            lambda s, b, t, r: r[0].update(passedTests=9),
            lambda s, b, t, r: s["configuration"].update(taefQuery="subset"),
        ]
        for mutation in mutations:
            args = fixture()
            mutation(*args)
            with self.subTest(mutation=mutation), self.assertRaises(Unavailable):
                validate_snapshot(*args)

    def test_latest_attempt_never_falls_back_to_successful_earlier_receipt(self):
        args = fixture()
        receipt = copy.deepcopy(args[0]["receipts"][0])
        receipt.update(attempt=2, errors=["failed"])
        args[0]["receipts"].append(receipt)
        with self.assertRaises(Unavailable):
            validate_snapshot(*args)

    def test_baseline_missing_or_incompatible(self):
        with self.assertRaises(Unavailable):
            decision(None, {}, None, {}, 0)
        baseline, _, _, _ = fixture()
        candidate = copy.deepcopy(baseline)
        candidate["configuration"]["policy"] = {"repair": "changed"}
        with patch("report_pr_coverage.load_snapshot",
                   side_effect=[(baseline, ("1", "os"), {}), (candidate, ("1", "os"), {})]):
            with self.assertRaises(Unavailable):
                decision(None, {}, {}, {}, 0)

    def test_summary_unavailable_is_not_a_pass(self):
        text = render({"status": "unavailable", "reason": "No baseline"}, "base", "merge", "head", "https://example/run")
        self.assertIn("unavailable", text)
        self.assertIn("No baseline", text)
        self.assertNotIn("no-regression", text)


class FakeGitHub:
    def __init__(self):
        self.comments, self.writes = [], []
        self.pull = {"state": "open", "base": {"sha": "base"}, "head": {"sha": "head"},
                     "merge_commit_sha": "merge"}

    def github_pages(self, path):
        return iter(self.comments)

    def get(self, path):
        return {"check_runs": []} if "check-runs" in path else self.pull

    def request(self, path, method, body):
        self.writes.append((path, method, body))
        if path.endswith("/comments") and method == "POST":
            self.comments.append({"id": 9, "body": body["body"], "user": {"login": "bot"}})


class ReportingTests(unittest.TestCase):
    def test_completed_comparisons_are_not_downloaded_again_but_unavailable_is_retried(self):
        gh = FakeGitHub()
        build = {"id": 123, "sourceVersion": "merge"}
        text = ("## WinUI PR coverage: no-regression\n"
                "Baseline `base`; candidate `merge`; PR head `head`.")
        gh.comments.append({"body": MARKER + "123:abc -->\n" + text, "user": {"login": "bot"}})
        with patch.dict(os.environ, {"COVERAGE_REPORTER_LOGIN": "bot"}):
            self.assertTrue(already_reported(gh, 1, build, gh.pull))
            gh.comments[0]["body"] = gh.comments[0]["body"].replace("no-regression", "unavailable")
            self.assertFalse(already_reported(gh, 1, build, gh.pull))
            gh.comments[0]["body"] = gh.comments[0]["body"].replace("unavailable", "regressed").replace("base`", "other`")
            self.assertFalse(already_reported(gh, 1, build, gh.pull))

    def test_warning_is_neutral_and_rerun_does_not_duplicate_comment(self):
        gh = FakeGitHub()
        build = {"id": 123, "sourceVersion": "merge", "_links": {"web": {"href": "https://example/run"}}}
        with patch.dict(os.environ, {"COVERAGE_REPORTER_LOGIN": "bot"}):
            report(gh, 1, build, gh.pull, {"status": "regressed"}, "Warning")
            first = len(gh.writes)
            report(gh, 1, build, gh.pull, {"status": "regressed"}, "Warning")
        self.assertEqual(len(gh.writes), first)
        self.assertEqual(gh.writes[0][2]["conclusion"], "neutral")

    def test_obsolete_revision_and_older_build_do_not_overwrite_comment(self):
        gh = FakeGitHub()
        build = {"id": 123, "sourceVersion": "obsolete"}
        with patch.dict(os.environ, {"COVERAGE_REPORTER_LOGIN": "bot"}):
            report(gh, 1, build, gh.pull, {"status": "regressed"}, "Warning")
            self.assertEqual(gh.writes, [])
            build["sourceVersion"] = "merge"
            gh.comments.append({"id": 9, "body": MARKER + "124:abcd -->\nNewer",
                                "user": {"login": "bot"}})
            report(gh, 1, build, gh.pull, {"status": "regressed"}, "Warning")
            self.assertEqual(gh.writes, [])

    def test_api_does_not_send_credentials_outside_approved_scope(self):
        with self.assertRaises(ValueError):
            Api("https://dev.azure.com/microsoft/", "secret").get("https://example.com/artifact")

    def test_dedicated_pipeline_and_protected_reporter_wiring(self):
        root = Path(__file__).resolve().parents[4]
        producer = (root / "build" / "WinUI-PRCoverage.yml").read_text()
        reporter = (root / "build" / "WinUI-PRCoverage-Report.yml").read_text()
        merge = (root / "build" / "AzurePipelinesTemplates" / "WinUI-MergeCodeCoverage-Job.yml").read_text()
        self.assertIn("publishPrCoverageSnapshot: true", producer)
        self.assertNotIn("CoverageGitHubToken", producer)
        self.assertIn("pr: none", reporter)
        self.assertIn("group: WinUI-PRCoverage-Reporting", reporter)
        self.assertIn("job: ReportCoverage", reporter)
        self.assertNotIn("deployment:", reporter)
        self.assertIn("lockBehavior: sequential", reporter)
        self.assertNotIn("task: PublishPipelineArtifact@", merge)
        self.assertIn("ob_artifactBaseName: 'PRCoverage_$(System.JobAttempt)'", merge)
        self.assertIn("artifactName: $(snapshotSourceArtifact)", merge)


if __name__ == "__main__":
    unittest.main()
