# Copyright (c) Microsoft Corporation. Licensed under the MIT License.

import copy
import json
import os
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

from pr_coverage import Unavailable, compare, render
import report_azure_coverage_actions as actions
from report_pr_coverage import decision, report, scan
from test_pr_coverage import FakeGitHub, fixture


class AzureActionsTests(unittest.TestCase):
    def test_only_trusted_default_branch_schedule_or_manual_can_report(self):
        trusted = {"GITHUB_REPOSITORY": "microsoft/microsoft-ui-xaml", "GITHUB_REF": "refs/heads/main",
                   "GITHUB_EVENT_NAME": "schedule"}
        for change in ({"GITHUB_REF": "refs/pull/1/merge"}, {"GITHUB_REF": "refs/heads/topic"},
                       {"GITHUB_EVENT_NAME": "pull_request_target"},
                       {"GITHUB_REPOSITORY": "fork/microsoft-ui-xaml"}):
            with self.subTest(change=change), patch.dict(os.environ, trusted | change, clear=True):
                with patch.object(actions, "scan") as worker:
                    with self.assertRaises(RuntimeError):
                        actions.run()
                    worker.assert_not_called()

    def test_reporter_uses_separate_read_token_bot_identity_and_run_provenance(self):
        env = {"GITHUB_REPOSITORY": "microsoft/microsoft-ui-xaml", "GITHUB_REF": "refs/heads/main",
               "GITHUB_EVENT_NAME": "workflow_dispatch", "GITHUB_RUN_ID": "123", "GITHUB_RUN_ATTEMPT": "2",
               "AZURE_DEVOPS_TOKEN": "azure-read-test-token", "GITHUB_TOKEN": "github-test-token",
               "COVERAGE_DEFINITION_ID": "42", "COVERAGE_TOLERANCE_PP": "0",
               "COVERAGE_REPORT_DIR": "reports", "COVERAGE_REPORTER_LOGIN": "untrusted-login"}
        with patch.dict(os.environ, env, clear=True), patch.object(actions, "scan") as worker:
            actions.run()
            ado, gh, definition, tolerance, out, url = worker.call_args.args
            self.assertEqual((ado.token, gh.token), ("azure-read-test-token", "github-test-token"))
            self.assertEqual((definition, tolerance, out), (42, 0, "reports"))
            self.assertEqual(url, "https://github.com/microsoft/microsoft-ui-xaml/actions/runs/123/attempts/2")
            self.assertEqual(os.environ["COVERAGE_REPORTER_LOGIN"], "github-actions[bot]")

    def test_azure_comparison_does_not_claim_unsupported_or_missing_native_changes(self):
        old, _, _, _ = fixture()
        old["commit"] = "base"
        new = copy.deepcopy(old)
        new.update(commit="merge", parents=["base", "head"])
        pull = {"base": {"sha": "base"}, "head": {"sha": "head"}}
        measured = {"M": {"controls/dev/a/a.cpp": {1: 1}}}
        for path, label in (("src/compiler/code.cs", "unsupported"), ("controls/dev/missing.cpp", "unmeasured")):
            changes = [{"old": path, "new": path, "added": {1}}]
            with self.subTest(path=path), patch("report_pr_coverage.load_snapshot", side_effect=[
                    (old, ("18", "os"), measured), (new, ("18", "os"), measured)]):
                with patch("report_pr_coverage.diff_for", return_value=(changes, "head")):
                    result = decision(None, {}, {"id": 99}, pull, 0)
                    self.assertEqual(result["status"], "unavailable")
                    self.assertTrue(result[label])
                    self.assertIn(path, render(result, "base", "merge", "head", "https://example/run"))

    def test_scan_rejects_missing_or_invalid_producer_identity(self):
        for value in (0, -1, True):
            with self.subTest(value=value), self.assertRaises(ValueError):
                scan(None, None, value, 0, "unused", "unused")

    def test_scan_uses_latest_current_pr_build_exact_baseline_and_shared_warning_policy(self):
        latest = {"id": 124, "sourceBranch": "refs/pull/1/merge", "reason": "pullRequest",
                  "sourceVersion": "merge", "repository": {"name": "microsoft/microsoft-ui-xaml"},
                  "_links": {"web": {"href": "https://example/124"}}}
        baseline = dict(latest, id=99, sourceBranch="refs/heads/main", sourceVersion="base", reason="individualCI")

        class FakeAzure:
            def values(self, path):
                return iter([baseline] if "branchName=" in path else [dict(latest, id=123), latest])

            def get(self, path):
                return baseline if "/99?" in path else latest

        for status in ("regressed", "unavailable"):
            gh = FakeGitHub()
            gh.pull["base"]["ref"] = "main"
            measured = compare({"M": {"a.cpp": {1: 1}}}, {"M": {"a.cpp": {1: 0}}}, [], 0)
            outcome = Unavailable("Incomplete test pass") if status == "unavailable" else None
            with self.subTest(status=status), tempfile.TemporaryDirectory() as directory:
                with patch.dict(os.environ, {"COVERAGE_REPORTER_LOGIN": "bot"}):
                    with patch("report_pr_coverage.decision", return_value=measured, side_effect=outcome) as worker:
                        scan(FakeAzure(), gh, 42, 0, directory, "https://github.com/example/report")
                        self.assertEqual(worker.call_count, 1)
                        self.assertEqual(worker.call_args.args[1:3], (latest, baseline))
                result = json.loads((Path(directory) / "pr-1.json").read_text())
                self.assertEqual((result["status"], result["buildId"]), (status, 124))
                self.assertEqual(result["reportUrl"], "https://github.com/example/report")
                self.assertEqual(gh.writes[0][2]["conclusion"], "neutral")
                self.assertEqual(len(gh.comments), 1)

    def test_github_reporter_never_edits_another_apps_check(self):
        gh = FakeGitHub()
        original_get = gh.get
        gh.get = lambda path: {"check_runs": [
            {"id": 7, "external_id": "123", "app": {"slug": "another-app"}}
        ]} if "check-runs" in path else original_get(path)
        build = {"id": 123, "sourceVersion": "merge", "_links": {"web": {"href": "https://example/run"}}}
        with patch.dict(os.environ, {"COVERAGE_REPORTER_LOGIN": "github-actions[bot]"}):
            report(gh, 1, build, gh.pull, {"status": "regressed"}, "Warning")
        self.assertEqual(gh.writes[0][:2], ("check-runs", "POST"))


if __name__ == "__main__":
    unittest.main()
