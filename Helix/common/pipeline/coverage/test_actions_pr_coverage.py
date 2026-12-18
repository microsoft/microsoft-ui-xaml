# Copyright (c) Microsoft Corporation. Licensed under the MIT License.
import io
import json
import os
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch
import zipfile

import actions_pr_coverage as coverage
from pr_coverage import Unavailable


BASE, HEAD = "a" * 40, "b" * 40
FILE = "dxaml/xcp/core/elements/example.cpp"
DIFF = f"""diff --git a/{FILE} b/{FILE}
--- a/{FILE}
+++ b/{FILE}
@@ -1 +1,2 @@
 existing();
+added();
"""


class CoveragePlanningTests(unittest.TestCase):
    def test_controls_preserve_full_cross_module_scope(self):
        plan = coverage.plan_changes([{"old": None, "new": "controls/dev/Button/Button.cpp"}])
        self.assertEqual(plan["modules"], coverage.MODULES)
        self.assertTrue(plan["runtimeRequired"])

    def test_deleted_native_sources_are_still_measured(self):
        plan = coverage.plan_changes([{"old": FILE, "new": None}])
        self.assertIn(FILE, plan["nativeChanges"])
        self.assertTrue(plan["runtimeRequired"])

    def test_test_changes_run_runtime_without_crediting_test_source(self):
        plan = coverage.plan_changes([{"old": None, "new": "controls/dev/Button/APITests/ButtonTests.cs"},
                                      {"old": None, "new": "dxaml/test/native/ButtonTests.cpp"}])
        self.assertTrue(plan["runtimeRequired"])
        self.assertEqual(plan["nativeChanges"], [])
        self.assertEqual(plan["unsupported"], [])

    def test_docs_are_not_applicable_but_other_languages_are_explicit(self):
        self.assertFalse(coverage.plan_changes(
            [{"old": None, "new": "docs/coverage.md"}])["runtimeRequired"])
        plan = coverage.plan_changes([{"old": None, "new": "src/XamlCompiler/Compiler.cs"}])
        self.assertEqual(plan["unsupported"], ["src/xamlcompiler/compiler.cs"])

    def test_coverage_infrastructure_self_validates_full_runtime(self):
        plan = coverage.plan_changes(
            [{"old": None, "new": "Helix/common/pipeline/coverage/actions_pr_coverage.py"}])
        self.assertEqual(plan["modules"], coverage.MODULES)
        self.assertTrue(plan["unsupported"])


class RuntimeComparisonTests(unittest.TestCase):
    def setUp(self):
        self.directory = tempfile.TemporaryDirectory()
        self.addCleanup(self.directory.cleanup)
        self.root = Path(self.directory.name)
        self.plan = coverage.plan_changes([{"old": FILE, "new": FILE}])
        self.plan.update(base=BASE, head=HEAD, pr=42, run="123", attempt="2")
        for revision, sha in (("base", BASE), ("head", HEAD)):
            path = self.root / f"pr-coverage-{revision}"
            path.mkdir()
            result = dict(schema=2, base=BASE, head=HEAD, pr="42", run="123", attempt="2",
                          revision=revision, sha=sha, scope="runtime", status="available",
                          flavor="x86chk", testSuite="DevTestSuite", modules=self.plan["modules"],
                          tests=10, expectedTests=10, passed=10, skipped=0, testCompletion=True,
                          testFilter="", failed=0, blocked=0, notRun=0, image="same image",
                          osVersion="same OS", coverageTool="same tool", policyHash="same policy")
            (path / "result.json").write_text(json.dumps(result), encoding="utf-8")
            modules = {m: {FILE + ":1": True, FILE + ":2": revision == "base"}
                       for m in self.plan["modules"]}
            (path / "module-lines.json").write_text(json.dumps(modules), encoding="utf-8")

    def edit(self, revision, filename, change):
        path = self.root / f"pr-coverage-{revision}" / filename
        data = json.loads(path.read_text())
        change(data)
        path.write_text(json.dumps(data), encoding="utf-8")

    def compare(self, tolerance=0):
        return coverage.comparison(self.root, self.plan, "123", "2", tolerance, DIFF)

    def test_weighted_deduplicated_regression_and_changed_lines(self):
        result = self.compare()
        self.assertEqual(result["status"], "regressed")
        self.assertEqual(result["metrics"][0]["baseline"]["total"], 2)
        self.assertEqual(result["metrics"][0]["delta"], -50)
        self.assertEqual(result["changedLines"], {"covered": 0, "total": 1, "percent": 0})

    def test_exact_tolerance_does_not_warn(self):
        self.assertEqual(self.compare(50)["status"], "no-regression")
        self.assertEqual(self.compare(49.99)["status"], "regressed")

    def test_changed_test_counts_are_allowed_with_same_suite(self):
        self.edit("head", "result.json", lambda d: d.update(tests=11, expectedTests=11, passed=11))
        self.assertEqual(self.compare()["tests"], {"base": 10, "head": 11})

    def test_zero_coverage_is_a_measurement_not_unavailable(self):
        self.edit("head", "module-lines.json",
                  lambda d: [d.update({m: {FILE + ":1": False, FILE + ":2": False}}) for m in d.copy()])
        self.assertEqual(self.compare()["metrics"][0]["candidate"]["percent"], 0)

    def test_normalized_duplicate_lines_preserve_a_hit(self):
        self.edit("head", "module-lines.json",
                  lambda d: d[self.plan["modules"][0]].update({FILE.upper() + ":1": False}))
        self.assertEqual(self.compare()["metrics"][0]["candidate"]["covered"], 1)

    def test_missing_failed_empty_and_old_attempts_are_rejected(self):
        for change in (dict(status="unavailable"), dict(tests=0), dict(failed=1),
                       dict(blocked=1), dict(notRun=1), dict(attempt="1"), dict(sha=BASE),
                       dict(expectedTests=11), dict(testCompletion=False),
                       dict(passed=0, skipped=10), dict(passed=9, skipped=1),
                       dict(testFilter="@Name='*smoke*'")):
            with self.subTest(change=change):
                path = self.root / "pr-coverage-head" / "result.json"
                original = path.read_text()
                self.edit("head", "result.json", lambda d: d.update(change))
                with self.assertRaises(Unavailable):
                    self.compare()
                path.write_text(original)

    def test_configuration_mismatches_are_rejected(self):
        for key in ("image", "osVersion", "coverageTool", "policyHash"):
            with self.subTest(key=key):
                path = self.root / "pr-coverage-head" / "result.json"
                original = path.read_text()
                self.edit("head", "result.json", lambda d: d.update({key: "different"}))
                with self.assertRaises(Unavailable):
                    self.compare()
                path.write_text(original)

    def test_unmeasured_changed_file_prevents_false_pass(self):
        missing = "dxaml/xcp/core/elements/notinstrumented.cpp"
        self.plan["nativeChanges"].append(missing)
        self.plan["changes"].append({"old": None, "new": missing})
        result = self.compare()
        self.assertEqual(result["status"], "unavailable")
        self.assertIn("new: " + missing, result["unmeasured"])

    def test_external_paths_and_nonboolean_hits_are_rejected(self):
        for records in ({"/external/code.cpp:1": True}, {FILE + ":1": 1},
                        {"dxaml/../external.cpp:1": True}, {FILE + ":0": True}):
            with self.subTest(records=records):
                path = self.root / "pr-coverage-head" / "module-lines.json"
                original = path.read_text()
                self.edit("head", "module-lines.json",
                          lambda d: d.update({self.plan["modules"][0]: records}))
                with self.assertRaises(Unavailable):
                    self.compare()
                path.write_text(original)

    def test_unsupported_code_is_not_claimed_as_covered(self):
        self.plan["unsupported"] = ["src/xamlcompiler/example.cs"]
        result = self.compare()
        self.assertEqual(result["status"], "unavailable")
        self.assertEqual(result["measuredStatus"], "regressed")


class FakeGitHub:
    def __init__(self):
        self.writes = []
        self.comments = []
        self.sha = HEAD

    def get(self, path):
        if path.startswith("pulls/"):
            return dict(state="open", base=dict(sha=BASE), head=dict(sha=self.sha))
        if "/check-runs?" in path:
            return {"check_runs": []}
        raise AssertionError(path)

    def github_pages(self, path):
        return iter(self.comments)

    def request(self, path, method, body):
        self.writes.append((path, method, body))


class ReportingTests(unittest.TestCase):
    def setUp(self):
        self.gh = FakeGitHub()
        self.plan = dict(base=BASE, head=HEAD, modules=coverage.MODULES)
        self.result = dict(status="unavailable", reason="No complete collection.")

    def test_neutral_check_and_single_bot_comment(self):
        self.assertEqual(coverage.publish(self.gh, 42, self.plan, self.result, "123", "2"), "published")
        self.assertEqual(self.gh.writes[0][2]["conclusion"], "neutral")
        body = self.gh.writes[1][2]["body"]
        self.assertTrue(body.startswith(coverage.MARKER))
        self.gh.comments = [dict(id=7, body=body,
                                user=dict(login="github-actions[bot]", type="Bot"))]
        self.gh.writes.clear()
        self.assertEqual(coverage.publish(self.gh, 42, self.plan, self.result, "123", "2"), "unchanged")
        self.assertFalse(any("/comments" in write[0] for write in self.gh.writes))

    def test_old_head_and_newer_completed_run_never_overwrite_comment(self):
        self.gh.sha = "c" * 40
        self.assertEqual(coverage.publish(self.gh, 42, self.plan, self.result, "123", "2"), "stale")
        self.assertEqual(self.gh.writes, [])
        self.gh.sha = HEAD
        self.gh.comments = [dict(id=7, body=coverage.MARKER + " run=124 attempt=1 digest=x -->",
                                user=dict(login="github-actions[bot]", type="Bot"))]
        self.assertEqual(coverage.publish(self.gh, 42, self.plan, self.result, "123", "2"), "superseded")
        self.assertEqual(self.gh.writes, [])

    def test_user_marker_does_not_authorize_editing_user_comment(self):
        self.gh.comments = [dict(id=7, body=coverage.MARKER + " run=999 attempt=1 -->",
                                user=dict(login="some-user", type="User"))]
        coverage.publish(self.gh, 42, self.plan, self.result, "123", "2")
        self.assertEqual(self.gh.writes[-1][0], "issues/42/comments")
        self.assertEqual(self.gh.writes[-1][1], "POST")

    def test_new_commit_between_writes_leaves_comment_untouched(self):
        with patch.object(coverage, "current_pull", side_effect=[True, True, False]):
            self.assertEqual(coverage.publish(self.gh, 42, self.plan, self.result, "123", "2"), "stale")
        self.assertEqual(len(self.gh.writes), 1)

    def test_untrusted_markup_is_escaped(self):
        self.result["reason"] = "<script>@someone|`[untrusted](https://example.com)"
        body = coverage.markdown(self.result, self.plan, "123")
        self.assertNotIn("<script>", body)
        self.assertNotIn("@someone", body)
        self.assertIn(r"\[untrusted\]", body)

    def test_artifacts_are_bounded_data_not_extracted(self):
        stream = io.BytesIO()
        with zipfile.ZipFile(stream, "w", zipfile.ZIP_DEFLATED) as archive:
            archive.writestr("result.json", json.dumps({"data": "x" * 1000}))
        with patch.object(coverage, "MAX_BYTES", 500):
            with self.assertRaises(Unavailable):
                coverage.snapshot_json(stream.getvalue(), ["result.json"])
        with self.assertRaises(Unavailable):
            coverage.snapshot_json(stream.getvalue(), ["plan.json"])

    def test_missing_plan_never_guesses_between_multiple_prs(self):
        run = dict(id=123, head_sha=HEAD, head_repository=dict(full_name="contributor/fork"))
        pr = dict(number=42, state="open", base=dict(sha=BASE, repo=dict(full_name="microsoft/microsoft-ui-xaml")),
                  head=dict(sha=HEAD, repo=dict(full_name="contributor/fork")))
        with patch.object(self.gh, "github_pages", return_value=iter([pr, dict(pr, number=43)])):
            with self.assertRaises(Unavailable):
                coverage.unavailable_without_plan(self.gh, run, 2)
        self.assertEqual(self.gh.writes, [])

    def test_unrelated_or_incomplete_workflow_run_is_rejected(self):
        run = dict(event="pull_request", status="completed", workflow_id=7,
                   repository=dict(full_name="microsoft/microsoft-ui-xaml"))
        for change in (dict(event="push"), dict(status="in_progress"), dict(workflow_id=8),
                       dict(repository=dict(full_name="unrelated/repo"))):
            with self.subTest(change=change):
                with patch.object(self.gh, "get", side_effect=[dict(run, **change), dict(id=7)]):
                    with self.assertRaises(Unavailable):
                        coverage.report(self.gh, 123, 2, "0")
        self.assertEqual(self.gh.writes, [])

    def test_malformed_plan_or_wrong_run_pr_reports_unavailable_without_trusting_it(self):
        run = dict(event="pull_request", status="completed", workflow_id=7, head_sha=HEAD,
                   repository=dict(full_name="microsoft/microsoft-ui-xaml"),
                   pull_requests=[dict(number=42)])
        plan = dict(schema=2, pr=42, base=BASE, head=HEAD, run="123", attempt="2")
        for invalid in ([], dict(plan, base=1), dict(plan, attempt="1"), dict(plan, pr=43)):
            with self.subTest(plan=invalid):
                stream = io.BytesIO()
                with zipfile.ZipFile(stream, "w") as archive:
                    archive.writestr("plan.json", json.dumps(invalid))
                with patch.object(self.gh, "get", side_effect=[
                        run, dict(id=7), dict(artifacts=[
                            dict(id=8, name="pr-coverage-plan-2", expired=False)])]), \
                        patch.object(self.gh, "request", return_value=(stream.getvalue(), {})), \
                        patch.object(coverage, "unavailable_without_plan", return_value="unavailable") as fallback:
                    self.assertEqual(coverage.report(self.gh, 123, 2, "0"), "unavailable")
                    fallback.assert_called_once_with(self.gh, run, 2)

    def test_failed_runtime_job_reports_collection_failure_not_missing_file(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            environment = dict(GITHUB_REPOSITORY="microsoft/microsoft-ui-xaml",
                               BASE_SHA=BASE, HEAD_SHA=HEAD, GITHUB_RUN_ID="123",
                               GITHUB_RUN_ATTEMPT="2", PR_NUMBER="42",
                               COVERAGE_TOLERANCE_PP="0", COVERAGE_COLLECTION_RESULT="failure",
                               GITHUB_STEP_SUMMARY=str(root / "summary.md"))
            with patch.dict(os.environ, environment), \
                    patch("sys.argv", ["coverage", "compare", "--root", directory]), \
                    patch.object(coverage, "fetch_pair"), \
                    patch.object(coverage, "changed_files", return_value=[dict(old=FILE, new=FILE)]), \
                    patch.object(coverage, "comparison") as compare:
                coverage.main()
                compare.assert_not_called()
            result = json.loads((root / "comparison.json").read_text())
            self.assertEqual(result["status"], "unavailable")
            self.assertIn("collection ended with 'failure'", result["reason"])
            self.assertNotIn("No such file", result["reason"])


if __name__ == "__main__":
    unittest.main()
