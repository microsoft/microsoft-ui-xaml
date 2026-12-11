"""End-to-end tests of the validation flow through the CLI, against a throwaway git repository."""

import io
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import unittest
from contextlib import redirect_stdout
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))

from agentstaging import cli  # noqa: E402
from agentstaging.models import PipelineState  # noqa: E402
from agentstaging.store import FileStore  # noqa: E402


def git(repo, *args):
    return subprocess.run(["git", *args], cwd=repo, check=True, capture_output=True, text=True).stdout.strip()


def commit(repo, path, subject, body=""):
    target = Path(repo) / path
    target.parent.mkdir(parents=True, exist_ok=True)
    with open(target, "a", encoding="utf-8") as handle:
        handle.write(subject + "\n")
    git(repo, "add", "-A")
    git(repo, "commit", "-q", "-m", subject + ("\n\n" + body if body else ""))
    return git(repo, "rev-parse", "HEAD")


def leg(results, arch, build="pass", bvt="pass", failures=None, infra=""):
    path = Path(results) / arch / "leg.json"
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps({"arch": arch, "build": build, "bvt": bvt, "changeTests": "pass",
                                "failures": failures or [], "buildErrors": [], "infraReason": infra}))


class ValidationFlowTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        root = Path(self.tmp.name)
        self.repo, self.state_dir = root / "repo", root / "state"
        self.repo.mkdir()
        git(self.repo, "init", "-q", "-b", "staging")
        git(self.repo, "config", "user.email", "t@example.com")
        git(self.repo, "config", "user.name", "t")
        self.lkg = commit(self.repo, "README.md", "initial")
        self.store = FileStore(self.state_dir)
        self.store.create("state", "pipeline", PipelineState(lkgSha=self.lkg).to_dict())
        env = {"AGENT_STAGING_GIT_DIR": str(self.repo), "GATEKEEPER_TOKEN": "", "GITHUB_TOKEN": "",
               "SYSTEM_ACCESSTOKEN": "", "TEAMS_WEBHOOK_URL": "", "GITHUB_STEP_SUMMARY": ""}
        patcher = mock.patch.dict(os.environ, env)
        patcher.start()
        self.addCleanup(patcher.stop)

    def tearDown(self):
        self.tmp.cleanup()

    def cli(self, *argv):
        out = io.StringIO()
        with redirect_stdout(out):
            code = cli.main(["--store", f"file:{self.state_dir}", "--dry-run", *argv])
        return code, out.getvalue()

    def plan(self, head):
        path = Path(self.tmp.name) / f"plan-{head[:7]}.json"
        code, _ = self.cli("validation-plan", "--head", head, "--out", str(path))
        self.assertEqual(code, 0)
        return path, json.loads(path.read_text())

    def finish(self, plan_path, run_id, **leg_args):
        results = Path(self.tmp.name) / f"results-{run_id}"
        leg(results, "x64fre", **leg_args.get("x64", {}))
        leg(results, "arm64fre", **leg_args.get("arm64", {}))
        return self.cli("validation-finish", "--plan", str(plan_path), "--results", str(results),
                        "--run-id", str(run_id), "--out", str(Path(self.tmp.name) / f"run-{run_id}.json"))

    def state(self):
        return PipelineState.from_dict(self.store.get("state", "pipeline").value)

    def test_green_run_creates_lkg_with_window_and_selectors(self):
        commit(self.repo, "controls/dev/NumberBox/NumberBox.cpp", "Fix NumberBox rounding (#101)",
               "PR-Owner: @alice\nTests: *.NumberBoxTests.ValidateRounding")
        head = commit(self.repo, "controls/dev/NumberBox/NumberBox.h", "Follow-up (#102)", "Depends-On: #101")
        plan_path, plan = self.plan(head)
        self.assertTrue(plan["run"])
        self.assertEqual([c["pr"] for c in plan["window"]], [101, 102])
        self.assertEqual(plan["window"][1]["dependsOn"], [101])
        self.assertEqual(plan["window"][0]["owner"], "alice")
        self.assertIn("*.NumberBoxTests.*", plan["selectors"])
        self.assertIn("*.NumberBoxTests.ValidateRounding", plan["selectors"])
        code, _ = self.finish(plan_path, 1)
        self.assertEqual(code, 0)
        state = self.state()
        self.assertEqual(state.lkgSha, head)
        self.assertEqual(state.consecutiveFailures, 0)
        self.assertEqual(len(self.store.list("lkg")), 1)

    def test_failure_ladder_freezes_then_reverts_then_stalls(self):
        head = commit(self.repo, "controls/dev/NumberBox/NumberBox.cpp", "Break NumberBox (#201)")
        failing = {"x64": {"bvt": "fail", "failures": [
            {"test": "NumberBoxTests::Rounding", "arch": "x64fre", "signature": "Assert failed", "attempts": 3}]}}
        plan_path, _ = self.plan(head)
        code, out = self.finish(plan_path, 10, **failing)
        self.assertEqual(code, 1)
        self.assertTrue(self.state().frozen)
        self.assertEqual(self.state().consecutiveFailures, 1)
        self.assertEqual(len(self.store.list("incidents")), 1)
        self.assertIn("culprit-search", out)

        head = commit(self.repo, "docs/x.md", "Docs (#202)")
        plan_path, _ = self.plan(head)
        code, out = self.finish(plan_path, 11, **failing)
        self.assertEqual(self.state().consecutiveFailures, 2)
        self.assertIn("revert", out)
        self.assertEqual(len(self.store.list("incidents")), 1, "repeat failure attaches to the open incident")

        head = commit(self.repo, "docs/y.md", "Docs (#203)")
        plan_path, _ = self.plan(head)
        self.finish(plan_path, 12, **failing)
        self.assertTrue(self.state().stalled)
        _, plan = self.plan(commit(self.repo, "docs/z.md", "Docs (#204)"))
        self.assertFalse(plan["run"], "stalled pipeline skips scheduled runs")

    def test_infra_failure_notifies_without_freezing(self):
        head = commit(self.repo, "controls/dev/NumberBox/NumberBox.cpp", "Change (#301)")
        plan_path, _ = self.plan(head)
        code, _ = self.finish(plan_path, 20, arm64={"bvt": "fail", "infra": "Helix job timed out"})
        self.assertEqual(code, 1)
        state = self.state()
        self.assertFalse(state.frozen)
        self.assertEqual(state.consecutiveFailures, 1)
        incident = self.store.list("incidents")[0][1].value
        self.assertEqual(incident["kind"], "infra")

    def test_same_head_is_not_revalidated(self):
        head = commit(self.repo, "docs/a.md", "Docs (#401)")
        plan_path, _ = self.plan(head)
        self.finish(plan_path, 30)
        _, plan = self.plan(head)
        self.assertFalse(plan["run"])

    def test_missing_leg_results_fail_as_infra(self):
        head = commit(self.repo, "docs/a.md", "Docs (#501)")
        plan_path, _ = self.plan(head)
        results = Path(self.tmp.name) / "partial"
        leg(results, "x64fre")
        code, _ = self.cli("validation-finish", "--plan", str(plan_path), "--results", str(results),
                           "--run-id", "40", "--out", str(Path(self.tmp.name) / "run-40.json"))
        self.assertEqual(code, 1)
        self.assertFalse(self.state().frozen)


if __name__ == "__main__":
    unittest.main()
