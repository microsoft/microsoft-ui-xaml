"""End-to-end tests of the validation flow through the CLI, against a throwaway git repository."""

import io
import json
import os
import re
from datetime import datetime, timezone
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


class Recorder:
    def __init__(self):
        self.calls = []

    def __getattr__(self, name):
        def call(*args, **kwargs):
            self.calls.append((name, args, kwargs))
            return {"id": 1, "number": 1}
        return call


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
               "SYSTEM_ACCESSTOKEN": "", "TEAMS_WEBHOOK_URL": "", "GITHUB_STEP_SUMMARY": "", "STAGING_CULPRIT_PIPELINE_ID": "7"}
        patcher = mock.patch.dict(os.environ, env)
        patcher.start()
        self.addCleanup(patcher.stop)
        self.github, self.ado, self.teams = Recorder(), Recorder(), Recorder()
        clients = mock.patch.object(cli, "_clients", return_value=(self.github, self.ado, self.teams))
        clients.start()
        self.addCleanup(clients.stop)

    def tearDown(self):
        self.tmp.cleanup()

    def cli(self, *argv, dry_run=False):
        out = io.StringIO()
        with redirect_stdout(out):
            code = cli.main(["--store", f"file:{self.state_dir}", *(["--dry-run"] if dry_run else []), *argv])
        return code, out.getvalue() + "\n".join(str(c) for c in self.github.calls + self.ado.calls + self.teams.calls)

    def plan(self, head):
        path = Path(self.tmp.name) / f"plan-{head[:7]}.json"
        code, _ = self.cli("validation-plan", "--head", head, "--out", str(path))
        self.assertEqual(code, 0)
        return path, json.loads(path.read_text())

    def finish(self, plan_path, run_id, dry_run=False, **leg_args):
        results = Path(self.tmp.name) / f"results-{run_id}"
        leg(results, "x64fre", **leg_args.get("x64", {}))
        leg(results, "arm64fre", **leg_args.get("arm64", {}))
        return self.cli("validation-finish", "--plan", str(plan_path), "--results", str(results),
                        "--run-id", str(run_id), "--out", str(Path(self.tmp.name) / f"run-{run_id}.json"),
                        dry_run=dry_run)

    def state(self):
        return PipelineState.from_dict(self.store.get("state", "pipeline").value)

    def probe_record(self, incident_id, sha, result, ran=("T::x",)):
        summary = Path(self.tmp.name) / f"summary-{sha[:7]}-{result}.json"
        summary.write_text(json.dumps({"result": result, "changeTestsRun": list(ran)}))
        return self.cli("probe-record", "--incident", incident_id, "--sha", sha, "--result", result,
                        "--tests-run", str(summary))

    def test_first_run_without_lkg_starts_at_fork_from_main_and_reads_utf8(self):
        git(self.repo, "branch", "main", self.lkg)
        self.store.update("state", "pipeline", lambda v: dict(v, lkgSha=""))
        head = commit(self.repo, "controls/dev/NumberBox/NumberBox.cpp", "Fix NumberBox — rounding ✓ (#121)")
        _, plan = self.plan(head)
        self.assertEqual([c["pr"] for c in plan["window"]], [121], "window is bounded by the fork from main")
        self.assertIn("—", plan["window"][0]["title"])

    def test_sync_merges_do_not_select_change_tests(self):
        base = git(self.repo, "rev-parse", "HEAD")
        git(self.repo, "checkout", "-q", "-b", "mainline", base)
        commit(self.repo, "controls/dev/NumberBox/NumberBox.cpp", "Main change (#900)")
        git(self.repo, "checkout", "-q", "staging")
        git(self.repo, "merge", "-q", "--no-ff", "-m", "Merge main into staging/agentic_signoff (1 commits)", "mainline")
        head = commit(self.repo, "docs/x.md", "Staging change (#901)", "Tests: *.InfoBadgeTests.InfoBadgeDisplayKindTest")
        _, plan = self.plan(head)
        self.assertEqual([c["kind"] for c in plan["window"]], ["sync", "agent"])
        self.assertNotIn("*.NumberBoxTests.*", plan["selectors"])
        self.assertIn("*.InfoBadgeTests.InfoBadgeDisplayKindTest", plan["selectors"])

    def test_sync_conflict_resolutions_keep_change_tests(self):
        base = git(self.repo, "rev-parse", "HEAD")
        git(self.repo, "checkout", "-q", "-b", cli.MAIN_BRANCH, base)
        commit(self.repo, "controls/dev/NumberBox/NumberBox.cpp", "Main change (#910)")
        commit(self.repo, "controls/dev/InfoBadge/InfoBadge.cpp", "Main change (#911)")
        git(self.repo, "checkout", "-q", "staging")
        commit(self.repo, "controls/dev/NumberBox/NumberBox.cpp", "Staging change (#912)")
        # Validated before the sync: only the sync merge itself is in the window.
        staging_parent = git(self.repo, "rev-parse", "HEAD")
        self.store.update("state", "pipeline", lambda v: dict(v, lkgSha=staging_parent))
        merge = subprocess.run(["git", "merge", "--no-ff", "-m", "Merge main into staging/agentic_signoff (2 commits)",
                                cli.MAIN_BRANCH], cwd=self.repo, capture_output=True, text=True)
        self.assertNotEqual(merge.returncode, 0)  # NumberBox.cpp conflicts
        (Path(self.repo) / "controls/dev/NumberBox/NumberBox.cpp").write_text("resolved\n", encoding="utf-8")
        git(self.repo, "add", "-A")
        git(self.repo, "commit", "-q", "--no-edit")
        _, plan = self.plan(git(self.repo, "rev-parse", "HEAD"))
        self.assertEqual([c["kind"] for c in plan["window"]], ["sync"])
        sync = [c for c in plan["window"] if c["kind"] == "sync"][0]
        self.assertEqual(sync["resolvedFiles"], ["controls/dev/NumberBox/NumberBox.cpp"])
        self.assertIn("*.NumberBoxTests.*", plan["selectors"])
        self.assertNotIn("*.InfoBadgeTests.*", plan["selectors"])

    def test_conflict_resolved_on_the_sync_pr_branch_keeps_change_tests(self):
        base = git(self.repo, "rev-parse", "HEAD")
        git(self.repo, "checkout", "-q", "-b", cli.MAIN_BRANCH, base)
        commit(self.repo, "controls/dev/NumberBox/NumberBox.cpp", "Main change (#920)")
        commit(self.repo, "controls/dev/InfoBadge/InfoBadge.cpp", "Main change (#921)")
        git(self.repo, "checkout", "-q", "staging")
        commit(self.repo, "controls/dev/NumberBox/NumberBox.cpp", "Staging change (#922)")
        staging_parent = git(self.repo, "rev-parse", "HEAD")
        self.store.update("state", "pipeline", lambda v: dict(v, lkgSha=staging_parent))
        # sync-main's conflict path: a sync branch from main, the owner merges staging into it and resolves there.
        git(self.repo, "checkout", "-q", "-b", "sync/main-x", cli.MAIN_BRANCH)
        resolve = subprocess.run(["git", "merge", "--no-ff", "-m", "Resolve sync conflicts", "staging"], cwd=self.repo,
                                 capture_output=True, text=True)
        self.assertNotEqual(resolve.returncode, 0)
        (Path(self.repo) / "controls/dev/NumberBox/NumberBox.cpp").write_text("resolved\n", encoding="utf-8")
        git(self.repo, "add", "-A")
        git(self.repo, "commit", "-q", "--no-edit")
        # The PR then merges into staging with a merge commit; this merge itself is clean.
        git(self.repo, "checkout", "-q", "staging")
        git(self.repo, "merge", "-q", "--no-ff", "-m", "Merge main into staging/agentic_signoff (2 commits) (#923)",
            "sync/main-x")
        _, plan = self.plan(git(self.repo, "rev-parse", "HEAD"))
        self.assertEqual([c["kind"] for c in plan["window"]], ["sync"])
        self.assertEqual(plan["window"][0]["resolvedFiles"], ["controls/dev/NumberBox/NumberBox.cpp"])
        self.assertIn("*.NumberBoxTests.*", plan["selectors"])
        self.assertNotIn("*.InfoBadgeTests.*", plan["selectors"])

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

    def test_arm64_build_only_run_creates_lkg(self):
        head = commit(self.repo, "controls/dev/NumberBox/NumberBox.cpp", "Fix NumberBox (#111)")
        plan_path, _ = self.plan(head)
        code, _ = self.finish(plan_path, 3, arm64={"bvt": "skipped"})
        self.assertEqual(code, 0)
        self.assertEqual(self.state().lkgSha, head)

    def test_arm64_build_failure_fails_the_run(self):
        head = commit(self.repo, "controls/dev/NumberBox/NumberBox.cpp", "Break arm64 (#112)")
        plan_path, _ = self.plan(head)
        code, _ = self.finish(plan_path, 4, arm64={"build": "fail", "bvt": "skipped"})
        self.assertEqual(code, 1)
        self.assertNotEqual(self.state().lkgSha, head)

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
        self.assertIn("queue_build", out, "culprit search queues the culprit pipeline")
        self.assertEqual(self.store.list("incidents")[0][1].value["state"], "culprit-search")

        head = commit(self.repo, "docs/x.md", "Docs (#202)")
        plan_path, _ = self.plan(head)
        code, out = self.finish(plan_path, 11, **failing)
        self.assertEqual(self.state().consecutiveFailures, 2)
        self.assertIn("/approve-revert", out)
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


    def test_dry_run_never_writes_the_real_store(self):
        head = commit(self.repo, "controls/dev/NumberBox/NumberBox.cpp", "Break (#601)")
        plan_path, _ = self.plan(head)
        before = {t: [k for k, _ in self.store.list(t)] for t in ("state", "incidents", "runs", "lkg")}
        self.finish(plan_path, 50, dry_run=True, x64={"bvt": "fail", "failures": [{"test": "T::x", "arch": "x64fre"}]})
        after = {t: [k for k, _ in self.store.list(t)] for t in ("state", "incidents", "runs", "lkg")}
        self.assertEqual(before, after)
        self.assertEqual(self.state().consecutiveFailures, 0)

    def test_shadow_bvt_plan_is_readable_by_validation_finish(self):
        # WinUI-Staging-ShadowBvt.yml writes its plan inline instead of running validation-plan.
        yml = (Path(__file__).resolve().parents[2] / "WinUI-Staging-ShadowBvt.yml").read_text(encoding="utf-8")
        entries = re.search(r"\$plan = \[ordered\]@\{(.*)\}", yml).group(1)
        values = {"$true": True, "@()": []}
        head = commit(self.repo, "docs/a.md", "Docs (#602)")
        plan = {}
        for entry in entries.split(";"):
            key, value = (part.strip() for part in entry.split("=", 1))
            plan[key] = values[value] if value in values else value.strip("'").replace("$(Build.SourceVersion)", head)
        plan_path = Path(self.tmp.name) / "shadow-plan.json"
        plan_path.write_text(json.dumps(plan))
        results = Path(self.tmp.name) / "shadow-results"
        leg(results, "x64fre")
        leg(results, "arm64fre")
        code, _ = self.cli("validation-finish", "--plan", str(plan_path), "--results", str(results),
                           "--run-id", "51", "--out", str(Path(self.tmp.name) / "run-51.json"), dry_run=True)
        self.assertEqual(code, 0)
        self.assertEqual(json.loads((Path(self.tmp.name) / "run-51.json").read_text())["sha"], head)


    def test_build_failure_plans_no_test_probes(self):
        head = commit(self.repo, "src/a.cpp", "Change (#706)")
        plan_path, _ = self.plan(head)
        self.finish(plan_path, 600, x64={"build": "fail"})
        incident_id = self.store.list("incidents")[0][0]
        out = Path(self.tmp.name) / "probe.json"
        code, _ = self.cli("probe-plan", "--incident", incident_id, "--out", str(out))
        self.assertEqual(code, 0)
        plan = json.loads(out.read_text())
        self.assertEqual(plan["probes"], [])
        self.assertIn("no failing tests", plan["skipped"])
        self.assertEqual(self.store.get("incidents", incident_id).value["state"], "unconfirmed")

    def test_concurrent_run_is_skipped_until_lock_released(self):
        head = commit(self.repo, "docs/a.md", "Docs (#701)")
        path = Path(self.tmp.name) / "p1.json"
        self.cli("validation-plan", "--head", head, "--out", str(path), "--run-id", "100")
        self.assertTrue(json.loads(path.read_text())["run"])
        other = Path(self.tmp.name) / "p2.json"
        self.cli("validation-plan", "--head", head, "--out", str(other), "--run-id", "101", "--force")
        self.assertFalse(json.loads(other.read_text())["run"])
        self.finish(path, 100)
        self.cli("validation-plan", "--head", head, "--out", str(other), "--run-id", "102", "--force")
        self.assertTrue(json.loads(other.read_text())["run"])

    def test_lock_is_released_when_recording_the_run_fails(self):
        head = commit(self.repo, "docs/a.md", "Docs (#702)")
        path = Path(self.tmp.name) / "p1.json"
        self.cli("validation-plan", "--head", head, "--out", str(path), "--run-id", "200")
        with mock.patch.object(cli, "_record_validation_run", side_effect=RuntimeError("HTTP 400")):
            with self.assertRaises(RuntimeError):
                self.finish(path, 200)
        other = Path(self.tmp.name) / "p2.json"
        self.cli("validation-plan", "--head", head, "--out", str(other), "--run-id", "201", "--force")
        self.assertTrue(json.loads(other.read_text())["run"])

    def test_retried_finish_after_takeover_records_nothing(self):
        head = commit(self.repo, "src/b.cpp", "Change (#707)")
        path = Path(self.tmp.name) / "pa.json"
        self.cli("validation-plan", "--head", head, "--out", str(path), "--run-id", "700")
        self.assertEqual(json.loads(path.read_text())["lockRunId"], "700")
        before = self.store.get("state", "pipeline").value
        locked, _ = cli.acquire_validation_lock(self.store, "701", cli.now_utc(), lambda _: "completed")
        self.assertTrue(locked)
        code, _ = self.finish(path, 700)
        self.assertEqual(code, 1)
        self.assertEqual(self.store.get("state", "pipeline").value, before)
        self.assertEqual(self.store.list("runs"), [])
        lock = self.store.get("locks", cli.LOCK_KEY).value
        self.assertEqual((lock["runId"], lock["released"]), ("701", False))

    def test_retry_of_the_same_failed_finish_can_record(self):
        head = commit(self.repo, "src/d.cpp", "Change (#709)")
        path = Path(self.tmp.name) / "pc.json"
        self.cli("validation-plan", "--head", head, "--out", str(path), "--run-id", "900")
        with mock.patch.object(cli, "load_state", side_effect=RuntimeError("transient read")):
            with self.assertRaises(RuntimeError):
                self.finish(path, 900)
        code, _ = self.finish(path, 900)
        self.assertEqual(code, 0)
        self.assertEqual(self.state().lastValidatedSha, head)
        self.assertTrue(self.store.get("locks", cli.LOCK_KEY).value["released"])

    def test_dry_run_plan_has_no_lease_and_finish_records(self):
        head = commit(self.repo, "src/e.cpp", "Change (#710)")
        path = Path(self.tmp.name) / "pd.json"
        self.cli("validation-plan", "--head", head, "--out", str(path), "--run-id", "950", dry_run=True)
        self.assertEqual(json.loads(path.read_text())["lockRunId"], "")
        code, _ = self.finish(path, 950, dry_run=True)
        self.assertEqual(code, 0)

    def test_retry_after_actions_fail_resumes_only_the_remaining_actions(self):
        head = commit(self.repo, "src/f.cpp", "Change (#711)")
        path = Path(self.tmp.name) / "pf.json"
        self.cli("validation-plan", "--head", head, "--out", str(path), "--run-id", "960")
        from agentstaging import executor as executor_module
        original = executor_module.Executor.run
        ran, failed = [], {"once": False}

        def flaky(self_, actions):
            for action in actions:
                if action["type"] == "set-variable" and not failed["once"]:
                    failed["once"] = True
                    raise RuntimeError("GitHub 502 while setting the variable")
                ran.append(action["type"])
            return original(self_, actions)

        with mock.patch.object(executor_module.Executor, "run", flaky):
            with self.assertRaises(RuntimeError):
                self.finish(path, 960)
            recorded = self.state()
            self.assertEqual((recorded.lastRunId, recorded.lastValidatedSha), ("960", head))
            before_retry = list(ran)
            self.assertIn("tag-lkg", before_retry)
            self.assertEqual([a["type"] for a in self.store.get("runs", "960").value["pendingActions"]],
                             ["set-variable"])
            with mock.patch.object(cli, "_record_validation_run", side_effect=AssertionError("recorded twice")):
                code, _ = self.finish(path, 960)
        self.assertEqual(code, 0)
        self.assertEqual(ran[len(before_retry):], ["set-variable"])
        self.assertEqual(self.store.get("runs", "960").value["pendingActions"], [])
        self.assertTrue(self.store.get("locks", cli.LOCK_KEY).value["released"])

    def test_rerun_jobs_with_new_results_are_refused_for_a_recorded_run(self):
        head = commit(self.repo, "src/h.cpp", "Change (#713)")
        path = Path(self.tmp.name) / "ph.json"
        self.cli("validation-plan", "--head", head, "--out", str(path), "--run-id", "980")
        failure = [{"test": "T.flaky", "signature": "boom"}]
        code, _ = self.finish(path, 980, x64={"bvt": "fail", "failures": failure})
        self.assertEqual((code, self.state().consecutiveFailures), (1, 1))
        lkg_before = self.state().lkgSha
        code, _ = self.finish(path, 980)
        self.assertEqual(code, 1)
        state = self.state()
        self.assertEqual((state.consecutiveFailures, state.lastResult, state.lkgSha), (1, "fail", lkg_before))
        self.assertTrue(self.store.get("locks", cli.LOCK_KEY).value["released"])

    def test_finish_retry_reclaims_after_a_plan_took_the_lock_and_skipped(self):
        head = commit(self.repo, "src/i.cpp", "Change (#714)")
        path = Path(self.tmp.name) / "pi.json"
        self.cli("validation-plan", "--head", head, "--out", str(path), "--run-id", "990")
        from agentstaging import executor as executor_module
        original, failed, ran = executor_module.Executor.run, {"once": False}, []

        def flaky(self_, actions):
            if actions and actions[0]["type"] == "set-variable" and not failed["once"]:
                failed["once"] = True
                raise RuntimeError("GitHub 502")
            ran.extend(a["type"] for a in actions)
            return original(self_, actions)

        with mock.patch.object(executor_module.Executor, "run", flaky):
            with self.assertRaises(RuntimeError):
                self.finish(path, 990)
            self.assertEqual([a["type"] for a in self.store.get("runs", "990").value["pendingActions"]],
                             ["set-variable"])
            # Plan 991 first decides to run, takes the lock, then skips on the re-check under the lock.
            other = Path(self.tmp.name) / "pj.json"
            decisions = iter([(True, "new commits"), (False, "head already validated")])
            with mock.patch("agentstaging.controller.should_run", side_effect=lambda *a, **k: next(decisions)):
                self.cli("validation-plan", "--head", head, "--out", str(other), "--run-id", "991")
            self.assertFalse(json.loads(other.read_text())["run"])
            lock = self.store.get("locks", cli.LOCK_KEY).value
            self.assertEqual((lock["runId"], lock["released"], lock["releaseReason"]), ("991", True, "plan-skip"))
            # Taking the lock drained run 990's pending action instead of losing it.
            self.assertEqual(ran[-1], "set-variable")
            self.assertEqual(self.store.get("runs", "990").value["pendingActions"], [])
            code, _ = self.finish(path, 990)
        self.assertEqual(code, 0)
        self.assertEqual(self.store.get("locks", cli.LOCK_KEY).value["runId"], "990")

    def test_after_skip_claim_needs_a_plan_skip_release(self):
        self.assertTrue(cli.acquire_validation_lock(self.store, "1300", cli.now_utc())[0])
        cli.release_validation_lock(self.store, "1300", cli.now_utc(), reason="finish-failed")
        self.assertEqual(cli.claim_validation_lock(self.store, "1299", cli.now_utc(), lambda: "1299"), "")
        self.assertEqual(self.store.get("locks", cli.LOCK_KEY).value["runId"], "1300")

    def test_stale_retry_cannot_overwrite_a_newer_recorded_run(self):
        head_a = commit(self.repo, "src/l.cpp", "Change (#717)")
        path_a = Path(self.tmp.name) / "pm.json"
        self.cli("validation-plan", "--head", head_a, "--out", str(path_a), "--run-id", "1100")
        self.assertEqual(self.finish(path_a, 1100)[0], 0)
        head_b = commit(self.repo, "src/m.cpp", "Change (#718)")
        path_b = Path(self.tmp.name) / "pn.json"
        self.cli("validation-plan", "--head", head_b, "--out", str(path_b), "--run-id", "1101")
        self.assertEqual(self.finish(path_b, 1101)[0], 0)
        lock_before = self.store.get("locks", cli.LOCK_KEY).value
        for _ in range(2):  # a refused claim writes nothing, so a second retry is refused the same way
            code, _ = self.finish(path_a, 1100)
            self.assertEqual(code, 1)
            self.assertEqual(self.store.get("locks", cli.LOCK_KEY).value, lock_before)
        state = self.state()
        self.assertEqual((state.lastRunId, state.lkgSha), ("1101", head_b))

    def test_after_skip_claim_needs_the_state_to_name_the_run(self):
        self.assertTrue(cli.acquire_validation_lock(self.store, "1200", cli.now_utc())[0])
        cli.release_validation_lock(self.store, "1200", cli.now_utc(), reason="plan-skip")
        self.assertEqual(cli.claim_validation_lock(self.store, "1198", cli.now_utc(), lambda: "1199"), "")
        self.assertEqual(self.store.get("locks", cli.LOCK_KEY).value["runId"], "1200")
        self.assertEqual(cli.claim_validation_lock(self.store, "1199", cli.now_utc(), lambda: "1199"), "after-skip")

    def test_release_never_touches_another_runs_lock(self):
        head = commit(self.repo, "src/j.cpp", "Change (#715)")
        path = Path(self.tmp.name) / "pk.json"
        self.cli("validation-plan", "--head", head, "--out", str(path), "--run-id", "1000")
        self.assertTrue(cli.acquire_validation_lock(self.store, "1001", cli.now_utc(), lambda _: "completed")[0])
        cli.release_validation_lock(self.store, "1000", cli.now_utc())
        lock = self.store.get("locks", cli.LOCK_KEY).value
        self.assertEqual((lock["runId"], lock["released"]), ("1001", False))

    def test_claim_refreshes_the_lock_age(self):
        from datetime import timedelta

        head = commit(self.repo, "src/k.cpp", "Change (#716)")
        path = Path(self.tmp.name) / "pl.json"
        self.cli("validation-plan", "--head", head, "--out", str(path), "--run-id", "1010")
        later = cli.now_utc() + timedelta(hours=7)
        self.assertTrue(cli.claim_validation_lock(self.store, "1010", later))
        self.assertFalse(cli.acquire_validation_lock(self.store, "1011", later, None)[0])

    def test_claim_and_takeover_compete_on_the_lock_etag(self):
        head = commit(self.repo, "src/g.cpp", "Change (#712)")
        path = Path(self.tmp.name) / "pg.json"
        self.cli("validation-plan", "--head", head, "--out", str(path), "--run-id", "970")
        seen = self.store.get("locks", cli.LOCK_KEY)
        self.assertTrue(cli.claim_validation_lock(self.store, "970", cli.now_utc()))
        from agentstaging.store import ConflictError
        with self.assertRaises(ConflictError):
            self.store.replace("locks", cli.LOCK_KEY, {"runId": "971", "at": "x", "released": False}, seen.etag)

    def test_plan_rechecks_after_taking_the_lock(self):
        head = commit(self.repo, "src/c.cpp", "Change (#708)")
        path = Path(self.tmp.name) / "pb.json"
        decisions = iter([(True, "new commits"), (False, "head already validated")])
        with mock.patch("agentstaging.controller.should_run", side_effect=lambda *a, **k: next(decisions)):
            self.cli("validation-plan", "--head", head, "--out", str(path), "--run-id", "800")
        plan = json.loads(path.read_text())
        self.assertEqual((plan["run"], plan["lockRunId"]), (False, ""))
        self.assertTrue(self.store.get("locks", cli.LOCK_KEY).value["released"])

    def test_build_failure_plans_no_test_probes(self):
        head = commit(self.repo, "src/a.cpp", "Change (#706)")
        plan_path, _ = self.plan(head)
        self.finish(plan_path, 600, x64={"build": "fail"})
        incident_id = self.store.list("incidents")[0][0]
        out = Path(self.tmp.name) / "probe.json"
        code, _ = self.cli("probe-plan", "--incident", incident_id, "--out", str(out))
        self.assertEqual(code, 0)
        plan = json.loads(out.read_text())
        self.assertEqual(plan["probes"], [])
        self.assertIn("no failing tests", plan["skipped"])
        self.assertEqual(self.store.get("incidents", incident_id).value["state"], "unconfirmed")

    def test_test_failure_probes_each_suspect_and_its_parent(self):
        first = commit(self.repo, "src/a.cpp", "Change (#721)")
        second = commit(self.repo, "src/b.cpp", "Change (#722)")
        third = commit(self.repo, "src/c.cpp", "Change (#723)")
        head = commit(self.repo, "src/d.cpp", "Change (#724)")
        plan_path, _ = self.plan(head)
        self.finish(plan_path, 610, x64={"bvt": "fail", "failures": [{"test": "T::x", "arch": "x64fre"}]})
        incident_id = self.store.list("incidents")[0][0]
        ranked = Path(self.tmp.name) / "ranked.json"
        ranked.write_text(json.dumps({"status": "ranked", "ranked": [{"pr": 722}]}))
        out = Path(self.tmp.name) / "probe.json"
        code, _ = self.cli("probe-plan", "--incident", incident_id, "--ranked", str(ranked), "--out", str(out))
        self.assertEqual(code, 0)
        # The LKG first, then the top suspect #722, its parent #721, then #723 (after the suspect; the failing head
        # needs no probe).
        self.assertEqual([p["sha"] for p in json.loads(out.read_text())["probes"]],
                         [self.lkg, second, first, third])

    def test_probe_record_confirms_while_a_revert_is_pending_and_reevaluates(self):
        first = commit(self.repo, "src/a.cpp", "Change (#731)")
        second = commit(self.repo, "src/b.cpp", "Change (#732)")
        third = commit(self.repo, "src/c.cpp", "Change (#733)")
        head = commit(self.repo, "src/d.cpp", "Change (#734)")
        plan_path, _ = self.plan(head)
        self.finish(plan_path, 620, x64={"bvt": "fail", "failures": [{"test": "T::x", "arch": "x64fre"}]})
        incident_id = self.store.list("incidents")[0][0]
        # A second failure while frozen proposes a revert before the probes finish.
        self.store.update("incidents", incident_id, lambda v: dict(v, state="revert-pending"))

        def record(sha, result):
            code, _ = self.probe_record(incident_id, sha, result)
            self.assertEqual(code, 0)
            return self.store.get("incidents", incident_id).value

        record(first, "pass")
        # #733 is unprobed and could be a fix (pass): no verdict yet.
        self.assertEqual(record(second, "fail")["culprits"], [])
        value = record(third, "fail")
        self.assertEqual((value["state"], value["culprits"]), ("revert-pending", [732]))

        # A slow recorder that wrote #732's result before #733's arrived publishes only now: it must not clear the
        # newer verdict with its older snapshot.
        original = FileStore.update

        def stale_snapshot(store, table, key, mutate, *args, **kwargs):
            value = original(store, table, key, mutate, *args, **kwargs)
            return {first: "pass", second: "fail"} if table == "probes" else value

        with mock.patch.object(FileStore, "update", stale_snapshot):
            self.assertEqual(record(second, "fail")["culprits"], [732])

    def test_a_later_head_pass_clears_the_verdict_and_its_state_together(self):
        parent = commit(self.repo, "src/a.cpp", "Change (#741)")
        head = commit(self.repo, "src/b.cpp", "Change (#742)")
        plan_path, _ = self.plan(head)
        self.finish(plan_path, 630, x64={"bvt": "fail", "failures": [{"test": "T::x", "arch": "x64fre"}]})
        incident_id = self.store.list("incidents")[0][0]

        def record(sha, result):
            code, _ = self.probe_record(incident_id, sha, result)
            self.assertEqual(code, 0)
            value = self.store.get("incidents", incident_id).value
            return value["state"], value["culprits"]

        # The parent passes, so the (implicitly failing) head is confirmed...
        self.assertEqual(record(parent, "pass"), ("culprit-confirmed", [742]))
        # ...until the already-queued head probe passes: the failure did not reproduce.
        self.assertEqual(record(head, "pass"), ("unconfirmed", []))

    def test_revert_refuses_a_verdict_that_changed_after_it_was_planned(self):
        head = commit(self.repo, "src/a.cpp", "Change (#751)")
        plan_path, _ = self.plan(head)
        self.finish(plan_path, 640, x64={"bvt": "fail", "failures": [{"test": "T::x", "arch": "x64fre"}]})
        incident_id = self.store.list("incidents")[0][0]
        self.store.update("incidents", incident_id, lambda v: dict(v, state="culprit-confirmed", culprits=[751]))
        from agentstaging import revert
        real_plan = revert.plan_revert

        def late_probe_clears_the_verdict(*args, **kwargs):
            self.store.update("incidents", incident_id, lambda v: dict(v, state="unconfirmed", culprits=[]))
            return real_plan(*args, **kwargs)

        with mock.patch.object(revert, "plan_revert", side_effect=late_probe_clears_the_verdict), \
                mock.patch.object(cli, "_revert_branch") as branch:
            code, out = self.cli("revert-execute", "--incident", incident_id)
        self.assertEqual(code, 1)
        self.assertIn("culprits changed", out)
        branch.assert_not_called()
        self.assertEqual(self.store.get("incidents", incident_id).value["state"], "unconfirmed")

    def test_a_second_worker_with_a_stale_plan_does_not_revert(self):
        head = commit(self.repo, "src/a.cpp", "Change (#752)")
        plan_path, _ = self.plan(head)
        self.finish(plan_path, 650, x64={"bvt": "fail", "failures": [{"test": "T::x", "arch": "x64fre"}]})
        incident_id = self.store.list("incidents")[0][0]
        self.store.update("incidents", incident_id, lambda v: dict(v, state="culprit-confirmed", culprits=[752]))
        from agentstaging import revert
        real_plan = revert.plan_revert

        def newer_worker_reverts_first(*args, **kwargs):
            # A newer probe moved the verdict and another worker already started reverting with it.
            self.store.update("incidents", incident_id, lambda v: dict(v, state="reverting", culprits=[999]))
            return real_plan(*args, **kwargs)

        with mock.patch.object(revert, "plan_revert", side_effect=newer_worker_reverts_first), \
                mock.patch.object(cli, "_revert_branch") as branch:
            code, out = self.cli("revert-execute", "--incident", incident_id)
        self.assertEqual(code, 1)
        self.assertIn("culprits changed", out)
        branch.assert_not_called()

    def test_probe_runs_bare_taef_names_and_a_pass_needs_every_failing_test_in_its_host(self):
        parent = commit(self.repo, "src/a.cpp", "Change (#761)")
        head = commit(self.repo, "src/b.cpp", "Change (#762)")
        plan_path, _ = self.plan(head)
        failures = [{"test": "WPF.N::Tests::A", "arch": "x64fre"}, {"test": "M.Tests.B", "arch": "x64fre"}]
        self.finish(plan_path, 660, x64={"bvt": "fail", "failures": failures})
        incident_id = self.store.list("incidents")[0][0]
        out = Path(self.tmp.name) / "probe.json"
        self.cli("probe-plan", "--incident", incident_id, "--out", str(out))
        self.assertEqual(json.loads(out.read_text())["probes"][0]["tests"], ["M.Tests.B", "N::Tests::A"])
        # The native test ran only in the default host: the passing managed test must not stand in for it.
        code, text = self.probe_record(incident_id, parent, "pass", ran=("M.Tests.B", "N::Tests::A"))
        self.assertEqual(code, 1)
        self.assertIn("WPF.N::Tests::A", text)
        self.assertIsNone(self.store.get("probes", incident_id))
        code, _ = self.probe_record(incident_id, parent, "pass", ran=("M.Tests.B", "WPF.N::Tests::A"))
        self.assertEqual(code, 0)
        self.assertEqual(self.store.get("incidents", incident_id).value["culprits"], [762])

    def probe_legs(self, incident_id, sha, failures=(), ran=("T::x", "T::y")):
        summary = Path(self.tmp.name) / f"legs-{sha[:7]}.json"
        summary.write_text(json.dumps({"legs": {"x64fre": {"failures": list(failures)}}, "changeTestsRun": list(ran)}))
        return self.cli("probe-record", "--incident", incident_id, "--sha", sha,
                        "--result", "fail" if failures else "pass", "--tests-run", str(summary))

    def failing_incident(self, run_id, failures):
        parent = commit(self.repo, f"src/{run_id}a.cpp", f"Change (#{run_id}1)")
        head = commit(self.repo, f"src/{run_id}b.cpp", f"Change (#{run_id}2)")
        self.finish(self.plan(head)[0], run_id, x64={"bvt": "fail", "failures": failures})
        return self.store.list("incidents")[0][0], parent, head

    def test_a_failure_the_lkg_already_has_is_pre_existing_and_blames_no_pr(self):
        same = {"test": "T::x", "arch": "x64fre", "signature": "img"}
        incident_id, parent, _ = self.failing_incident(800, [same])
        self.assertEqual(self.probe_legs(incident_id, parent, [same])[0], 0)
        self.assertEqual(self.probe_legs(incident_id, self.lkg, [same])[0], 0)
        value = self.store.get("incidents", incident_id).value
        self.assertEqual((value["state"], value["culprits"]), ("unconfirmed", []))
        self.assertIn("fails the same way at the LKG", value["history"][-1]["reason"])
        self.assertEqual(self.store.get("probes", incident_id).value, {})

    def test_only_the_tests_the_lkg_passes_are_bisected(self):
        old = {"test": "T::x", "arch": "x64fre", "signature": "img"}
        new = {"test": "T::y", "arch": "x64fre", "signature": "crash"}
        incident_id, parent, _ = self.failing_incident(810, [old, new])
        self.probe_legs(incident_id, self.lkg, [old])
        out = Path(self.tmp.name) / "probe-810.json"
        self.cli("probe-plan", "--incident", incident_id, "--out", str(out))
        plan = json.loads(out.read_text())
        self.assertEqual((plan["preExisting"], plan["probes"][0]["tests"]), (["T::x"], ["T::y"]))
        # The parent still fails T::x (pre-existing) but passes T::y: the head's PR is the culprit.
        self.assertEqual(self.probe_legs(incident_id, parent, [old])[0], 0)
        self.assertEqual(self.store.get("incidents", incident_id).value["culprits"], [8102])

    def test_a_probe_failing_for_another_reason_is_not_a_reproduction(self):
        failure = {"test": "T::x", "arch": "x64fre", "signature": "assert"}
        incident_id, parent, _ = self.failing_incident(820, [failure])
        self.probe_legs(incident_id, self.lkg)
        self.probe_legs(incident_id, parent, [dict(failure, signature="timeout")])
        self.assertEqual(self.store.get("probes", incident_id).value, {parent: "different-failure"})
        value = self.store.get("incidents", incident_id).value
        self.assertEqual((value["state"], value["culprits"]), ("unconfirmed", []))

    def lkg_record(self, known=()):
        tag = "staging-lkg/20261201-0000"
        self.store.create("lkg", tag, {"sha": self.lkg, "tag": tag, "runId": "1", "createdAt": "2026-12-01T00:00:00Z",
                                       "knownFailures": list(known)})
        return tag

    def test_a_change_test_failing_as_at_the_lkg_neither_freezes_nor_blames(self):
        img = {"test": "T::img", "arch": "x64fre", "signature": "master"}
        old = self.lkg_record([img])
        head = commit(self.repo, "src/a.cpp", "Change (#861)")
        code, _ = self.finish(self.plan(head)[0], 860, x64={"failures": [img]})
        self.assertEqual(code, 0)
        state = self.state()
        self.assertEqual((state.frozen, state.consecutiveFailures, state.lkgSha), (False, 0, head))
        self.assertEqual(self.store.list("incidents"), [])
        new = [s.value for k, s in self.store.list("lkg") if k != old][0]
        self.assertEqual([k["test"] for k in new["knownFailures"]], ["T::img"])

    def test_a_pre_existing_change_test_failure_is_resolved_and_unfrozen_by_the_lkg_probe(self):
        img = {"test": "T::img", "arch": "x64fre", "signature": "master"}
        tag = self.lkg_record()
        head = commit(self.repo, "src/a.cpp", "Change (#871)")
        self.finish(self.plan(head)[0], 870, x64={"failures": [img]})
        incident_id = self.store.list("incidents")[0][0]
        self.assertEqual((self.state().frozen, self.store.get("runs", "870").value["baselinePending"]), (True, True))
        self.assertEqual(self.probe_legs(incident_id, self.lkg, [img], ran=("T::img",))[0], 0)
        self.assertEqual(self.store.get("incidents", incident_id).value["state"], "resolved")
        state = self.state()
        self.assertEqual((state.frozen, state.consecutiveFailures), (False, 0))
        self.assertEqual([k["test"] for k in self.store.get("lkg", tag).value["knownFailures"]], ["T::img"])

    def test_a_change_test_the_lkg_passes_is_a_regression(self):
        failure = {"test": "T::x", "arch": "x64fre", "signature": "assert"}
        self.lkg_record()
        owners = dict(cli.config.load_owners())
        owners["failurePolicy"] = dict(owners.get("failurePolicy") or {}, holdWhileBaselinePending=False)
        head = commit(self.repo, "src/a.cpp", "Change (#881)")
        with mock.patch.object(cli.config, "load_owners", return_value=owners):
            self.finish(self.plan(head)[0], 880, x64={"failures": [failure]})
        incident_id = self.store.list("incidents")[0][0]
        self.assertFalse(self.state().frozen)
        self.probe_legs(incident_id, self.lkg, ran=("T::x",))
        self.assertTrue(self.state().frozen)
        self.assertNotEqual(self.store.get("incidents", incident_id).value["state"], "resolved")

    def test_a_regression_verdict_freezes_once_and_not_after_an_operator_unfreeze(self):
        failure = {"test": "T::x", "arch": "x64fre", "signature": "assert"}
        self.lkg_record()
        owners = dict(cli.config.load_owners())
        owners["failurePolicy"] = dict(owners.get("failurePolicy") or {}, holdWhileBaselinePending=False)
        head = commit(self.repo, "src/a.cpp", "Change (#891)")
        with mock.patch.object(cli.config, "load_owners", return_value=owners):
            self.finish(self.plan(head)[0], 890, x64={"failures": [failure]})
            incident_id = self.store.list("incidents")[0][0]
            self.probe_legs(incident_id, self.lkg, ran=("T::x",))
            self.assertTrue(self.state().frozen)
            self.store.update("state", "pipeline", lambda v: dict(v, frozen=False))  # /staging unfreeze
            self.probe_legs(incident_id, self.lkg, ran=("T::x",))
        self.assertFalse(self.state().frozen)

    def test_an_open_infra_incident_does_not_keep_a_pre_existing_failure_frozen(self):
        img = {"test": "T::img", "arch": "x64fre", "signature": "master"}
        self.lkg_record()
        head = commit(self.repo, "src/a.cpp", "Change (#901)")
        self.finish(self.plan(head)[0], 900, x64={"infra": "agent lost"})
        head = commit(self.repo, "src/b.cpp", "Change (#902)")
        self.finish(self.plan(head)[0], 901, x64={"failures": [img]})
        pending = next(k for k, v in self.store.list("incidents") if v.value["runId"] == "901")
        self.probe_legs(pending, self.lkg, [img], ran=("T::img",))
        self.assertFalse(self.state().frozen)

    def test_the_lkg_must_reproduce_each_architecture(self):
        x64 = {"test": "T::img", "arch": "x64fre", "signature": "master"}
        arm = dict(x64, arch="arm64fre")
        tag = self.lkg_record()
        head = commit(self.repo, "src/a.cpp", "Change (#911)")
        self.finish(self.plan(head)[0], 910, x64={"failures": [x64]}, arm64={"failures": [arm]})
        incident_id = self.store.list("incidents")[0][0]
        summary = Path(self.tmp.name) / "lkg-arch.json"
        summary.write_text(json.dumps({"legs": {"x64fre": {"failures": [x64]}, "arm64fre": {"failures": []}},
                                       "changeTestsRun": ["T::img"]}))
        self.cli("probe-record", "--incident", incident_id, "--sha", self.lkg, "--result", "fail",
                 "--tests-run", str(summary))
        self.assertNotEqual(self.store.get("incidents", incident_id).value["state"], "resolved")
        self.assertTrue(self.state().frozen)
        self.assertEqual([(k["test"], k["arch"]) for k in self.store.get("lkg", tag).value["knownFailures"]],
                         [("T::img", "x64fre")])

    def held_failure(self, run_id, failure, path):
        head = commit(self.repo, path, f"Change (#{run_id}1)")
        self.finish(self.plan(head)[0], run_id, x64={"failures": [failure]})
        return next(k for k, v in self.store.list("incidents") if v.value["runId"] == str(run_id))

    def test_a_second_different_change_test_failure_while_frozen_gets_its_own_search(self):
        self.lkg_record()
        self.held_failure(920, {"test": "T::a", "arch": "x64fre", "signature": "a"}, "src/a.cpp")
        second = self.held_failure(921, {"test": "T::b", "arch": "x64fre", "signature": "b"}, "src/b.cpp")
        queued = [c[1][2]["incidentId"] for c in self.ado.calls if c[0] == "queue_build"]
        self.assertIn(second, queued)

    def test_a_decided_regression_gets_the_revert_proposal_on_the_next_failure(self):
        failure = {"test": "T::x", "arch": "x64fre", "signature": "assert"}
        self.lkg_record()
        incident_id = self.held_failure(930, failure, "src/a.cpp")
        self.probe_legs(incident_id, self.lkg, ran=("T::x",))
        self.assertEqual(self.store.get("incidents", incident_id).value["baselineDecided"], "regression")
        head = commit(self.repo, "src/b.cpp", "Change (#9312)")
        self.finish(self.plan(head)[0], 931, x64={"failures": [failure]})
        run = self.store.get("runs", "931").value
        self.assertFalse(run["baselinePending"])
        # The revert step ran: the incident waits for /approve-revert.
        self.assertEqual(self.store.get("incidents", incident_id).value["state"], "revert-pending")

    def test_a_retry_finishes_a_verdict_whose_write_failed(self):
        img = {"test": "T::img", "arch": "x64fre", "signature": "master"}
        self.lkg_record()
        incident_id = self.held_failure(940, img, "src/a.cpp")
        from agentstaging import incidents
        real = incidents.transition
        calls = {"n": 0}

        def flaky(*args, **kwargs):
            if args[2] == "resolved" and calls["n"] == 0:
                calls["n"] += 1
                raise RuntimeError("store unavailable")
            return real(*args, **kwargs)

        with mock.patch.object(incidents, "transition", side_effect=flaky):
            with self.assertRaises(RuntimeError):
                self.probe_legs(incident_id, self.lkg, [img], ran=("T::img",))
            self.probe_legs(incident_id, self.lkg, [img], ran=("T::img",))
        self.assertEqual(self.store.get("incidents", incident_id).value["state"], "resolved")
        state = self.state()
        self.assertEqual((state.frozen, state.consecutiveFailures), (False, 0))

    def test_an_operator_freeze_or_unfreeze_wins_over_the_automatic_verdict(self):
        img = {"test": "T::img", "arch": "x64fre", "signature": "master"}
        self.lkg_record()
        incident_id = self.held_failure(950, img, "src/a.cpp")
        self.store.update("state", "pipeline", lambda v: dict(v, frozen=True, frozenBy="operator"))  # /staging freeze
        self.probe_legs(incident_id, self.lkg, [img], ran=("T::img",))
        self.assertTrue(self.state().frozen)

        failure = {"test": "T::x", "arch": "x64fre", "signature": "assert"}
        self.store.update("state", "pipeline", lambda v: dict(v, frozen=False, frozenBy=""))
        regression = self.held_failure(951, failure, "src/b.cpp")
        self.store.update("state", "pipeline", lambda v: dict(v, frozen=False, frozenBy="",
                                                             operatorUnfrozenAt="2099-01-01T00:00:00Z"))
        self.probe_legs(regression, self.lkg, ran=("T::x",))
        self.assertFalse(self.state().frozen)

    def test_a_reproduced_failure_counts_when_another_failing_test_did_not_run(self):
        crash = {"test": "T::x", "arch": "x64fre", "signature": "crash"}
        other = {"test": "T::y", "arch": "x64fre", "signature": "assert"}
        incident_id, parent, _ = self.failing_incident(840, [crash, other])
        # T::x crashes the host again, so T::y never runs: still a reproduction.
        self.assertEqual(self.probe_legs(incident_id, parent, [crash], ran=("T::x",))[0], 0)
        self.assertEqual(self.store.get("probes", incident_id).value, {parent: "fail"})
        # A pass still needs every failing test to have run.
        code, _ = self.probe_legs(incident_id, self.lkg, (), ran=("T::x",))
        self.assertEqual(code, 0)  # the LKG's outcomes are kept as evidence, never as a window result
        code, _ = self.probe_legs(incident_id, parent, (), ran=("T::x",))
        self.assertEqual(code, 1)

    def test_a_pr_is_not_blamed_when_the_lkg_fails_differently(self):
        failure = {"test": "T::x", "arch": "x64fre", "signature": "assert"}
        incident_id, parent, _ = self.failing_incident(850, [failure])
        self.probe_legs(incident_id, self.lkg)
        self.probe_legs(incident_id, parent, [failure])
        self.assertEqual(self.store.get("incidents", incident_id).value["culprits"], [8501])
        self.probe_legs(incident_id, self.lkg, [dict(failure, signature="timeout")])
        value = self.store.get("incidents", incident_id).value
        self.assertEqual((value["state"], value["culprits"]), ("unconfirmed", []))

    def test_a_one_pr_window_is_not_blamed_without_a_passing_lkg_probe(self):
        failure = {"test": "T::x", "arch": "x64fre", "signature": "assert"}
        head = commit(self.repo, "src/a.cpp", "Change (#861)")
        self.finish(self.plan(head)[0], 860, x64={"bvt": "fail", "failures": [failure]})
        incident_id = self.store.list("incidents")[0][0]

        def verdict():
            value = self.store.get("incidents", incident_id).value
            return value["state"], value["culprits"]

        def planned():
            out = Path(self.tmp.name) / "probe-860.json"
            self.cli("probe-plan", "--incident", incident_id, "--out", str(out))
            return [p["sha"] for p in json.loads(out.read_text())["probes"]]

        # The head reproduces, but the LKG has no result yet (still running, or lost to infrastructure).
        _, text = self.probe_legs(incident_id, head, [failure])
        self.assertEqual(verdict(), ("unconfirmed", []))
        self.assertIn('"lkgResult": "not-run"', text)
        self.assertEqual(planned(), [self.lkg])
        # An LKG that doesn't build never ran the tests: kept as evidence and not queued again.
        code, text = self.cli("probe-record", "--incident", incident_id, "--sha", self.lkg, "--result", "unbuildable")
        self.assertEqual((code, verdict()), (0, ("unconfirmed", [])))
        self.assertIn('"lkgResult": "unbuildable"', text)
        self.assertEqual(self.store.get("probes", incident_id).value, {head: "fail", self.lkg: "unbuildable"})
        self.assertEqual(planned(), [])
        # A later probe of the LKG that runs the tests replaces it.
        self.probe_legs(incident_id, self.lkg)
        self.assertEqual(verdict(), ("culprit-confirmed", [861]))

    def test_a_new_failure_while_frozen_gets_its_own_culprit_search(self):
        head = commit(self.repo, "src/a.cpp", "Change (#831)")
        self.finish(self.plan(head)[0], 830, x64={"bvt": "fail", "failures": [{"test": "T::x", "arch": "x64fre"}]})
        head = commit(self.repo, "src/b.cpp", "Change (#832)")
        self.finish(self.plan(head)[0], 831, x64={"bvt": "fail", "failures": [{"test": "T::other", "arch": "x64fre"}]})
        incidents = sorted(k for k, _ in self.store.list("incidents"))
        self.assertEqual(len(incidents), 2)
        queued = [c[1][2]["incidentId"] for c in self.ado.calls if c[0] == "queue_build"]
        self.assertEqual(sorted(queued), incidents)
        run = self.store.get("runs", "831").value
        self.assertNotIn("revert", [a["type"] for a in run.get("pendingActions", [])])

    def test_probe_record_decides_on_the_window_of_the_run_the_incident_tracks_now(self):
        parent = commit(self.repo, "src/a.cpp", "Change (#771)")
        head_a = commit(self.repo, "src/b.cpp", "Change (#772)")
        failing = {"x64": {"bvt": "fail", "failures": [{"test": "T::x", "arch": "x64fre"}]}}
        self.finish(self.plan(head_a)[0], 670, **failing)
        incident_id = self.store.list("incidents")[0][0]
        commit(self.repo, "src/c.cpp", "Change (#773)")
        self.finish(self.plan(git(self.repo, "rev-parse", "HEAD"))[0], 671, **failing)
        self.assertEqual(self.store.get("incidents", incident_id).value["runId"], "671")
        self.store.update("incidents", incident_id, lambda v: dict(v, runId="670"))
        original = FileStore.update

        def run_671_attaches_first(store, table, key, mutate, *args, **kwargs):
            if table == "incidents" and key == incident_id:
                original(store, table, key, lambda v: dict(v, runId="671"))
            return original(store, table, key, mutate, *args, **kwargs)

        with mock.patch.object(FileStore, "update", run_671_attaches_first):
            code, _ = self.probe_record(incident_id, parent, "pass")
        self.assertEqual(code, 0)
        # Run 670's window would confirm #772; in run 671's window the later #773 is still unprobed.
        self.assertEqual(self.store.get("incidents", incident_id).value["culprits"], [])

    def test_finish_keeps_a_kill_switch_accepted_after_it_read_the_state(self):
        head = commit(self.repo, "src/a.cpp", "Change (#781)")
        plan_path, _ = self.plan(head)
        real_load = cli.load_state

        def load_then_kill_switch(store):
            state = real_load(store)
            store.update("state", "pipeline", lambda v: dict(v, killSwitch=True, killSwitchReason="stop"))
            return state

        with mock.patch.object(cli, "load_state", side_effect=load_then_kill_switch):
            code, _ = self.finish(plan_path, 680)
        self.assertEqual(code, 0)
        state = self.state()
        self.assertEqual((state.killSwitch, state.killSwitchReason, state.lastRunId, state.lastValidatedSha),
                         (True, "stop", "680", head))

    def test_retry_after_a_failed_state_save_still_sends_the_incident_notifications(self):
        head = commit(self.repo, "src/a.cpp", "Change (#791)")
        plan_path, _ = self.plan(head)
        failing = {"x64": {"bvt": "fail", "failures": [{"test": "T::x", "arch": "x64fre"}]}}
        with mock.patch.object(cli, "save_state", side_effect=RuntimeError("store 503")):
            with self.assertRaises(RuntimeError):
                self.finish(plan_path, 690, **failing)
        self.assertEqual(self.store.list("incidents")[0][1].value.get("notifications", []), [])
        code, _ = self.finish(plan_path, 690, **failing)
        self.assertEqual(code, 1)
        cards = [json.dumps(c[1]) for c in self.teams.calls if c[0] == "post_card"]
        self.assertTrue(any("Staging break" in card for card in cards), cards)
        self.assertTrue(self.store.list("incidents")[0][1].value["notifications"])
        self.assertEqual(self.store.get("runs", "690").value["pendingActions"], [])

    def test_sync_is_skipped_while_frozen(self):
        self.store.update("state", "pipeline", lambda v: dict(v, frozen=True))
        with mock.patch.object(cli, "_git") as run_git:
            code, out = self.cli("sync-main")
        self.assertEqual(code, 0)
        self.assertIn("frozen", out)
        run_git.assert_not_called()

    def test_kill_switch_stops_sync_and_promotion_monitor(self):
        self.store.update("state", "pipeline", lambda v: dict(v, killSwitch=True, killSwitchReason="incident"))
        self.store.create("promotions", "promote/a", {"pr": 55, "state": "open", "lkgSha": self.lkg})
        with mock.patch.object(cli, "_git") as run_git:
            code, out = self.cli("sync-main")
        self.assertEqual(code, 0)
        self.assertIn("kill switch on", out)
        run_git.assert_not_called()
        code, out = self.cli("promotion-monitor")
        self.assertEqual(code, 0)
        self.assertIn("kill switch on", out)
        self.assertEqual(self.github.calls, [])
        self.assertNotIn("lastCheckedAt", self.store.get("promotions", "promote/a").value)

    def merged_promotion(self, parents):
        self.store.create("promotions", "promote/a", {"pr": 55, "state": "open", "lkgSha": self.lkg})
        self.github.get_pr = lambda number: {"number": 55, "state": "closed", "merged": True,
                                             "merge_commit_sha": "m55"}
        self.github.get_commit = lambda sha: {"sha": sha, "parents": [{"sha": p} for p in parents]}
        self.assertEqual(self.cli("promotion-monitor")[0], 0)
        return self.store.get("promotions", "promote/a").value

    def test_merged_promotion_with_a_merge_commit_is_recorded_without_alert(self):
        promo = self.merged_promotion(["main", "lkg"])
        self.assertEqual((promo["state"], promo["mergedAs"], promo["mergeCommitSha"]), ("merged", "merge", "m55"))
        self.assertEqual(self.teams.calls, [])

    def test_squash_merged_promotion_is_recorded_and_alerts_pipeline_owners(self):
        promo = self.merged_promotion(["main"])
        self.assertEqual((promo["state"], promo["mergedAs"]), ("merged", "squash"))
        alert = json.dumps([c[1] for c in self.teams.calls if c[0] == "post_card"])
        self.assertIn("Reconnect staging after a squash-merged promotion", alert)
        comments = [c[1] for c in self.github.calls if c[0] == "create_comment"]
        self.assertEqual(comments[0][0], 55)
        self.assertEqual(promo["mergeAlertsPending"], [])

    def test_undelivered_squash_alert_stays_pending_and_is_retried(self):
        post_card = self.teams.post_card
        self.teams.post_card = mock.Mock(side_effect=RuntimeError("Teams unavailable"))
        promo = self.merged_promotion(["main"])
        self.assertEqual(promo["state"], "merged")
        self.assertTrue(promo["mergeAlertsPending"], "the alert must not be dropped when Teams fails")
        self.teams.post_card = post_card
        self.assertEqual(self.cli("promotion-monitor")[0], 0)
        self.assertEqual(self.store.get("promotions", "promote/a").value["mergeAlertsPending"], [])
        alert = json.dumps([c[1] for c in self.teams.calls if c[0] == "post_card"])
        self.assertIn("Reconnect staging after a squash-merged promotion", alert)

    def request(self, command, *args):
        # process-requests polls comments first; there are none here.
        self.github.list_issue_comments_since = lambda since: []
        self.store.append("requests", {"at": "2026-12-11T00:00:00Z", "command": command, "args": list(args),
                                       "reason": "r", "actor": "op", "status": "pending"}, "2026-12-11T00:00:00Z")

    def requests(self):
        return {s.value["command"]: s.value["status"] for _, s in self.store.list("requests")}

    def test_process_requests_polls_comments_with_an_app_token(self):
        # No webhook receiver is hosted, so App-token runs read slash commands by polling too.
        self.github.app_token = True
        self.github.list_issue_comments_since = lambda since: [{
            "id": 21, "body": "/staging pause maintenance", "created_at": "2026-12-11T11:56:00Z",
            "updated_at": "2026-12-11T11:56:00Z", "user": {"login": "alice", "type": "User"},
            "issue_url": "https://api.github.com/repos/o/r/issues/9", "html_url": "https://github.com/o/r/issues/9#c21"}]
        self.github.list_team_members = lambda org, slug: [{"login": "alice"}]
        with mock.patch.object(cli, "now_utc", return_value=datetime(2026, 12, 11, 12, 0, tzinfo=timezone.utc)):
            self.assertEqual(self.cli("process-requests")[0], 0)
        self.assertEqual(self.store.get("comments", "21").value["result"], "ok")

    def test_promote_and_sync_requests_send_no_undeclared_force_parameter(self):
        self.request("promotion.promote")
        self.request("staging.run-now")
        with mock.patch.dict(os.environ, {"STAGING_PROMOTION_PIPELINE_ID": "11", "STAGING_VALIDATION_PIPELINE_ID": "12"}):
            self.assertEqual(self.cli("process-requests")[0], 0)
        queued = {c[1][0]: c[1][2] for c in self.ado.calls if c[0] == "queue_build"}
        self.assertEqual(queued, {11: {}, 12: {"force": "true"}})

    def test_eject_uses_the_requested_pr(self):
        from agentstaging.models import LkgRecord

        for i, (sha, prs) in enumerate((("l0", [5]), ("l1", [10, 11]), ("l2", [12]), ("l3", [13]))):
            self.store.create("lkg", f"staging-lkg/2026121{i}-0000", LkgRecord(
                sha=sha, tag=f"staging-lkg/2026121{i}-0000", runId=str(i), createdAt=f"2026-12-1{i}T00:00:00Z",
                prs=prs).to_dict())
        manifest = {"prs": [{"pr": 10}, {"pr": 11}, {"pr": 12}]}
        self.store.create("promotions", "promote/a", {"pr": 55, "state": "open", "lkgSha": "l2", "manifest": manifest})
        self.request("eject", "99")
        self.cli("process-requests")
        self.assertTrue(self.requests()["eject"].startswith("failed: #99 is not in promotion PR #55"))
        self.assertEqual(self.store.get("promotions", "promote/a").value["state"], "open")
        self.request("eject", "#10")
        self.cli("process-requests")
        flags = {s.value["sha"]: s.value["promotable"] for _, s in self.store.list("lkg")}
        # l1 is older than the promoted LKG (l2) but already contains #10.
        self.assertEqual(flags, {"l0": True, "l1": False, "l2": False, "l3": False})
        promo = self.store.get("promotions", "promote/a").value
        self.assertEqual((promo["state"], promo["ejectedPrs"], promo["recutRequested"]), ("closed", [10], True))

    def amend(self, pr=55, **pr_overrides):
        """Queue `/promotion amend` from PR `pr`, process it and return the request's status."""
        self.github.list_issue_comments_since = lambda since: []
        live = dict({"number": 55, "state": "open", "merged": False, "base": {"ref": "main"},
                     "head": {"ref": "promote/a", "sha": "h2"}, "body": "Manifest", "merge_commit_sha": "m2",
                     "mergeable": True}, **pr_overrides)
        self.github.get_pr = lambda number: live
        key = self.store.append("requests", {"at": "2026-12-11T00:00:00Z", "command": "promotion.amend", "args": [],
                                             "reason": "review fixes", "actor": "op", "status": "pending", "pr": pr},
                                "2026-12-11T00:00:00Z")
        with mock.patch.object(cli, "now_utc", return_value=datetime(2026, 12, 11, 6, 0, tzinfo=timezone.utc)):
            self.cli("process-requests")
        return self.store.get("requests", key).value["status"]

    def stopped_promotion(self):
        self.store.create("promotions", "promote/a", {
            "pr": 55, "state": "stopped", "stopReason": "unexpected-head", "branch": "promote/a", "lkgSha": "l1",
            "expectedHeadSha": "l1", "openedAt": "2026-12-11T02:30:00Z", "reminded": True,
            "validationRequestedFor": "m1"})

    def test_amend_accepts_commits_on_top_of_the_lkg_and_resumes_monitoring(self):
        self.stopped_promotion()
        self.github.compare = lambda base, head: {
            "status": "ahead", "behind_by": 0, "base": base, "head": head,
            "commits": [{"sha": "c1", "commit": {"message": "Fix review nit\n\ndetails", "author": {"name": "Dev"}},
                         "author": {"login": "dev"}}]}
        self.assertEqual(self.amend(), "done")
        promo = self.store.get("promotions", "promote/a").value
        self.assertEqual((promo["state"], promo["expectedHeadSha"], promo["amendedAt"]),
                         ("open", "h2", "2026-12-11T06:00:00Z"))
        self.assertFalse({"stopReason", "reminded", "validationRequestedFor"} & set(promo))
        self.assertEqual(promo["amendments"], [{
            "at": "2026-12-11T06:00:00Z", "actor": "op", "reason": "review fixes", "fromSha": "l1", "toSha": "h2",
            "commits": [{"sha": "c1", "title": "Fix review nit", "author": "dev"}]}])
        body = next(c[1][1] for c in self.github.calls if c[0] == "update_pr_body")
        self.assertTrue(body.startswith("Manifest") and "### Amendments" in body and "Fix review nit" in body)
        audited = [s.value for _, s in self.store.list("audit") if s.value["action"] == "promotion.amend"]
        self.assertEqual((audited[0]["target"], audited[0]["details"]["toSha"]), ("#55", "h2"))

        # The monitor picks the promotion up again on the accepted head; approvals before the amendment don't count.
        self.github.list_approval_reviews = lambda number: [{"login": "a", "submittedAt": "2026-12-11T05:00:00Z"}]
        self.github.list_check_conclusions = lambda sha: {"WinUI-GitHub-PR": "pending"}
        with mock.patch.object(cli, "now_utc", return_value=datetime(2026, 12, 11, 6, 10, tzinfo=timezone.utc)):
            self.assertEqual(self.cli("promotion-monitor")[0], 0)
        promo = self.store.get("promotions", "promote/a").value
        self.assertEqual((promo["state"], promo["validationRequestedFor"]), ("open", "m2"))
        status = next(c[1][2] for c in self.github.calls if c[0] == "upsert_marked_comment")
        self.assertIn("Approvals after amendment 1: 0/2", status)
        self.assertIn("### Amendments", status)

    def test_amend_lists_only_commits_since_the_accepted_head(self):
        # The cut merged main into the branch (h1): comparing with the LKG would list main's commits too.
        self.stopped_promotion()
        self.store.update("promotions", "promote/a", lambda v: dict(v, expectedHeadSha="h1"))

        def compare(base, head):
            shas = {"l1": ["main1", "h1", "c1"], "h1": ["c1"]}[base]
            return {"status": "ahead", "behind_by": 0,
                    "commits": [{"sha": s, "commit": {"message": s, "author": {"name": "Dev"}}} for s in shas]}

        self.github.compare = compare
        self.assertEqual(self.amend(), "done")
        amendment = self.store.get("promotions", "promote/a").value["amendments"][-1]
        self.assertEqual((amendment["fromSha"], [c["sha"] for c in amendment["commits"]]), ("h1", ["c1"]))

    def test_amend_rejects_heads_not_built_on_the_lkg_and_other_prs(self):
        self.stopped_promotion()
        self.github.compare = lambda base, head: {"status": "diverged", "behind_by": 2, "ahead_by": 1, "commits": []}
        self.assertTrue(self.amend().startswith("failed: head h2 does not build on LKG l1"))
        self.assertTrue(self.amend(pr=None).startswith("failed: /promotion amend must be issued"))
        self.assertEqual(self.amend(pr=77), "failed: #77 is not an open promotion PR")
        self.github.compare = lambda base, head: {"status": "ahead", "behind_by": 0, "commits": []}
        self.assertEqual(self.amend(state="closed"), "failed: promotion PR #55 is not open")
        self.assertTrue(self.amend(base={"ref": "staging/agentic_signoff"}).startswith(
            "failed: #55 is not the promotion PR from promote/a"))
        promo = self.store.get("promotions", "promote/a").value
        self.assertEqual((promo["state"], promo["expectedHeadSha"]), ("stopped", "l1"))
        self.assertNotIn("amendments", promo)

    def test_stale_promotion_alerts_once_per_day(self):
        self.store.update("state", "pipeline", lambda v: dict(v, frozen=True))
        self.store.create("lkg", "old", {"sha": "a" * 40, "tag": "staging-lkg/20261208-0100", "runId": "1",
                                         "createdAt": "2026-12-08T01:00:00Z"})
        # Tue 15 Dec 2026 09:00 IST: Wed, Thu, Fri, Mon and Tue are 5 working days after the LKG.
        with mock.patch.object(cli, "now_utc", return_value=datetime(2026, 12, 15, 3, 30, tzinfo=timezone.utc)):
            self.cli("promotion-cut")
            self.cli("promotion-cut")
        alerts = [c for c in self.teams.calls if c[0] == "post_card"]
        self.assertEqual(len(alerts), 1)
        self.assertIn("5 working days", json.dumps(alerts[0][1]))

    def test_replayed_actions_keep_an_operator_resume(self):
        from agentstaging.executor import Executor

        # The failed Finish recorded a stall, then an operator ran /staging resume (stalled=false) before the drain.
        self.store.update("state", "pipeline", lambda v: dict(v, lastRunId="1600", stalled=False, frozen=True),
                          default={})
        self.store.create("runs", "1600", {"pendingActions": [
            {"type": "disable-schedule"}, {"type": "notify", "stage": "stalled", "title": "Stalled"},
            {"type": "set-variable", "name": "STAGING_FROZEN", "value": "true"}]})
        github = Recorder()
        executor = Executor(False, github, Recorder(), Recorder(), self.store, {}, cli.now_utc())
        cli._drain_pending_actions(self.store, executor, "1600")
        self.assertFalse(self.state().stalled)
        self.assertEqual(self.store.get("runs", "1600").value["pendingActions"], [])
        variables = [c[1] for c in github.calls if c[0] == "set_actions_variable"]
        self.assertEqual(variables, [("STAGING_FROZEN", "true")])

    def test_replay_publishes_the_freeze_before_a_failing_action(self):
        from agentstaging.executor import Executor

        self.store.update("state", "pipeline", lambda v: dict(v, lastRunId="1700", frozen=True), default={})
        self.store.create("runs", "1700", {"pendingActions": [
            {"type": "freeze"}, {"type": "culprit-search", "incident": "INC-1"},
            {"type": "set-variable", "name": "STAGING_FROZEN", "value": "true"}]})

        class BrokenAdo(Recorder):
            def list_builds_since(self, *a, **k):
                raise RuntimeError("ADO 503")

            def queue_build(self, *a, **k):
                raise RuntimeError("ADO 503")

        github = Recorder()
        executor = Executor(False, github, BrokenAdo(), Recorder(), self.store, {}, cli.now_utc(), {"culprit": 7})
        with self.assertRaises(RuntimeError):
            cli._drain_pending_actions(self.store, executor, "1700")
        self.assertIn(("STAGING_FROZEN", "true"), [c[1] for c in github.calls if c[0] == "set_actions_variable"])
        self.assertEqual([a["type"] for a in self.store.get("runs", "1700").value["pendingActions"]],
                         ["culprit-search"])

    def test_pending_actions_stop_the_plan_without_the_clients_to_run_them(self):
        from agentstaging.executor import Executor

        self.store.create("runs", "1400", {"pendingActions": [{"type": "set-variable", "name": "STAGING_FROZEN",
                                                               "value": "true"}]})
        executor = Executor(False, None, Recorder(), Recorder(), self.store, {}, cli.now_utc())
        with self.assertRaises(RuntimeError):
            cli._drain_pending_actions(self.store, executor, "1400")
        self.assertEqual(len(self.store.get("runs", "1400").value["pendingActions"]), 1)
        executor.github = Recorder()
        cli._drain_pending_actions(self.store, executor, "1400")
        self.assertEqual(self.store.get("runs", "1400").value["pendingActions"], [])
        self.assertIn("set_actions_variable", [c[0] for c in executor.github.calls])

    def test_plan_fails_and_releases_when_pending_actions_cannot_run(self):
        head = commit(self.repo, "src/n.cpp", "Change (#719)")
        self.store.update("state", "pipeline", lambda v: dict(v, lastRunId="1500"), default={})
        self.store.create("runs", "1500", {"pendingActions": [{"type": "set-variable", "name": "X", "value": "1"}]})
        path = Path(self.tmp.name) / "po.json"
        with mock.patch.object(cli, "_clients", return_value=(None, Recorder(), Recorder())):
            with self.assertRaises(RuntimeError):
                self.cli("validation-plan", "--head", head, "--out", str(path), "--run-id", "1501")
        lock = self.store.get("locks", cli.LOCK_KEY).value
        self.assertEqual((lock["runId"], lock["released"], lock["releaseReason"]), ("1501", True, "plan-failed"))
        self.assertEqual(len(self.store.get("runs", "1500").value["pendingActions"]), 1)

    def test_lock_is_released_when_reading_state_fails(self):
        head = commit(self.repo, "docs/b.md", "Docs (#703)")
        path = Path(self.tmp.name) / "p1.json"
        self.cli("validation-plan", "--head", head, "--out", str(path), "--run-id", "300")
        with mock.patch.object(cli, "load_state", side_effect=RuntimeError("transient read")):
            with self.assertRaises(RuntimeError):
                self.finish(path, 300)
        other = Path(self.tmp.name) / "p2.json"
        self.cli("validation-plan", "--head", head, "--out", str(other), "--run-id", "301", "--force")
        self.assertTrue(json.loads(other.read_text())["run"])

    def test_failed_lock_release_fails_a_passing_finish(self):
        head = commit(self.repo, "docs/c.md", "Docs (#704)")
        path = Path(self.tmp.name) / "p1.json"
        self.cli("validation-plan", "--head", head, "--out", str(path), "--run-id", "400")
        with mock.patch.object(cli, "release_validation_lock", side_effect=RuntimeError("release failed")):
            with self.assertRaises(RuntimeError):
                self.finish(path, 400)

    def test_recording_error_wins_when_release_also_fails(self):
        head = commit(self.repo, "docs/d.md", "Docs (#705)")
        path = Path(self.tmp.name) / "p1.json"
        self.cli("validation-plan", "--head", head, "--out", str(path), "--run-id", "500")
        with mock.patch.object(cli, "_record_validation_run", side_effect=ValueError("record")), \
                mock.patch.object(cli, "release_validation_lock", side_effect=RuntimeError("release")):
            with self.assertRaisesRegex(ValueError, "record"):
                self.finish(path, 500)


class ValidationLockTests(unittest.TestCase):
    """Taking over the validation lock depends on whether the holder's ADO run is still active."""

    def setUp(self):
        from datetime import datetime, timezone

        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.store = FileStore(self.tmp.name)
        self.start = datetime(2026, 12, 18, 12, 0, tzinfo=timezone.utc)
        self.assertTrue(cli.acquire_validation_lock(self.store, "100", self.start)[0])

    def later(self, hours):
        from datetime import timedelta

        return self.start + timedelta(hours=hours)

    def test_running_holder_keeps_the_lock_past_the_stale_age(self):
        locked, why = cli.acquire_validation_lock(self.store, "101", self.later(9), lambda _: "running")
        self.assertFalse(locked)
        self.assertIn("100", why)

    def test_finished_holder_that_never_released_gives_the_lock_up_at_once(self):
        locked, why = cli.acquire_validation_lock(self.store, "101", self.later(1), lambda _: "completed")
        self.assertTrue(locked)
        self.assertIn("finished run 100", why)

    def test_unknown_holder_status_falls_back_to_the_stale_age(self):
        def unknown(_):
            raise RuntimeError("ADO unavailable")

        self.assertFalse(cli.acquire_validation_lock(self.store, "101", self.later(1), unknown)[0])
        self.assertTrue(cli.acquire_validation_lock(self.store, "101", self.later(7), unknown)[0])

    def test_ado_status_maps_build_states(self):
        class Ado:
            def get_build(self, build_id):
                return {"status": {1: "inProgress", 2: "completed", 3: "notStarted"}[build_id]}

        status = cli._ado_run_status(Ado())
        self.assertEqual([status("1"), status("2"), status("3"), status("x")], ["running", "completed", "running", None])
        self.assertIsNone(cli._ado_run_status(None))


class PromotionReviewerTests(unittest.TestCase):
    def test_tier1_reviewers_first_and_deduplicated(self):
        from agentstaging.models import StagingCommit

        area_owners = {"areas": [
            {"id": "C4", "tier": "Tier 2 - WinUI Controls", "reviewers": ["navdev", "shared"],
             "paths": ["controls/dev/NavigationView/**"]},
            {"id": "P1", "tier": "Tier 1 - Platform", "reviewers": ["coredev", "Shared"],
             "paths": ["dxaml/xcp/core/core/**"]}]}
        commits = [StagingCommit(sha="1", pr=1, files=["controls/dev/NavigationView/a.cpp"]),
                   StagingCommit(sha="2", pr=2, files=["dxaml/xcp/core/core/b.cpp"])]
        self.assertEqual(cli.promotion_reviewers(commits, area_owners, exclude={"coredev"}),
                         ["Shared", "navdev"])

    def test_authors_come_from_the_trailer_and_the_staging_pr_without_bots_or_the_automation(self):
        from agentstaging.models import StagingCommit

        class GitHub:
            def get_pr(self, number):
                if number == 3:
                    raise RuntimeError("404")
                return {"user": {"login": {1: "Dev-A", 2: "copilot-swe-agent[bot]", 4: "automation"}[number]}}

        commits = [StagingCommit(sha="1", pr=1, owner="dev-a"), StagingCommit(sha="2", pr=2, owner="dev-b"),
                   StagingCommit(sha="3", pr=3, owner="dev-c"), StagingCommit(sha="4", pr=4),
                   StagingCommit(sha="5", pr=0)]
        self.assertEqual(cli.promotion_authors(GitHub(), commits, exclude={"Automation"}),
                         {1: ["dev-a"], 2: ["dev-b"], 3: ["dev-c"]})
        self.assertEqual(cli.promotion_authors(None, commits), {1: ["dev-a"], 2: ["dev-b"], 3: ["dev-c"]})

    def test_authors_are_requested_first_but_leave_room_for_area_experts(self):
        authors = [f"a{i}" for i in range(12)]
        picked = cli.promotion_review_requests(authors, ["A0", "e1", "e2", "e3", "e4", "e5", "e6"])
        self.assertEqual(picked, authors[:10] + ["e1", "e2", "e3", "e4", "e5"])

    def test_a_refused_reviewer_does_not_block_the_others(self):
        class GitHub:
            requested = []

            def request_reviewers(self, number, reviewers):
                if "outsider" in reviewers:
                    raise RuntimeError("422 not a collaborator")
                self.requested += reviewers

        github = GitHub()
        cli._request_promotion_reviewers(github, 9, ["dev-a", "outsider", "expert"])
        self.assertEqual(github.requested, ["dev-a", "expert"])


class ReviewPrepareTests(unittest.TestCase):
    def test_request_matches_cortex_contract(self):
        from agentstaging import config

        request, pre = cli.review_request(config.load_policy(), "verifier", 13001, "a" * 40, "b" * 40, "C:/runs/13001")
        self.assertEqual(request["review_role"], "verifier")
        self.assertEqual(request["expected_target_ref"], "staging/agentic_signoff")
        self.assertTrue(request["run_root"].replace("\\", "/").endswith("/verifier"))
        self.assertEqual({s["role"] for s in request["seats"]},
                         {"cortex-winui_architect", "winui-cortex-reviewer", "cortex-winui_regression_reviewer"})
        self.assertEqual(len({s["id"] for s in request["seats"]}), len(request["seats"]))
        self.assertNotIn("publication_consent", request)
        self.assertEqual(pre["target"], {"provider": "github", "repository": "microsoft/microsoft-ui-xaml",
                                         "base_branch": "staging/agentic_signoff", "pr": 13001, "head": "a" * 40})
        self.assertEqual(pre["permissions"], ["run-local-review"])

    def test_culprit_input_skips_sync_commits(self):
        run = {"runId": 5, "sha": "h" * 40, "lkgSha": "l" * 40, "buildErrors": [{"file": "a.cpp", "line": 3}],
               "failures": [{"test": "T.x", "signature": "boom"}],
               "window": [{"sha": "1" * 40, "pr": 11, "files": ["a.cpp"], "kind": "agent"},
                          {"sha": "2" * 40, "pr": 0, "files": [], "kind": "sync"}]}
        doc = cli.culprit_input(run)
        self.assertEqual([p["pr"] for p in doc["prs"]], [11])
        self.assertEqual(doc["failures"][0]["message"], "boom")


class SyncMainTests(unittest.TestCase):
    """sync-main against a local origin, on a clone with no git identity (like a build agent)."""

    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        root = Path(self.tmp.name)
        seed, origin, self.clone = root / "seed", root / "origin.git", root / "clone"
        seed.mkdir()
        git(seed, "init", "-q", "-b", cli.MAIN_BRANCH)
        git(seed, "config", "user.email", "t@example.com")
        git(seed, "config", "user.name", "t")
        commit(seed, "shared.txt", "base")
        git(seed, "branch", cli.STAGING_BRANCH)
        self.seed = seed
        git(root, "init", "-q", "--bare", str(origin))
        git(seed, "remote", "add", "origin", str(origin))
        git(seed, "push", "-q", "origin", cli.MAIN_BRANCH, cli.STAGING_BRANCH)
        git(root, "clone", "-q", str(origin), str(self.clone))
        git(self.clone, "config", "user.useConfigOnly", "true")
        empty = root / "empty.gitconfig"
        empty.write_text("")
        env = {"AGENT_STAGING_GIT_DIR": str(self.clone), "GIT_CONFIG_GLOBAL": str(empty), "GIT_CONFIG_NOSYSTEM": "1",
               "STAGING_GIT_NAME": "sync-bot", "STAGING_GIT_EMAIL": "sync-bot@users.noreply.github.com"}
        patcher = mock.patch.dict(os.environ, env)
        patcher.start()
        self.addCleanup(patcher.stop)
        for name in ("GIT_AUTHOR_NAME", "GIT_AUTHOR_EMAIL", "GIT_COMMITTER_NAME", "GIT_COMMITTER_EMAIL"):
            os.environ.pop(name, None)
        self.github = Recorder()
        clients = mock.patch.object(cli, "_clients", return_value=(self.github, Recorder(), None))
        clients.start()
        self.addCleanup(clients.stop)

    def push(self, branch, path, subject):
        git(self.seed, "checkout", "-q", branch)
        commit(self.seed, path, subject)
        git(self.seed, "push", "-q", "origin", branch)

    def sync(self):
        err = io.StringIO()
        with redirect_stdout(io.StringIO()), mock.patch.object(sys, "stderr", err):
            code = cli.main(["--store", f"file:{Path(self.tmp.name) / 'state'}", "sync-main"])
        return code, err.getvalue()

    def test_merges_with_configured_identity_when_agent_has_none(self):
        self.push(cli.STAGING_BRANCH, "staging.txt", "staging change")
        self.push(cli.MAIN_BRANCH, "main.txt", "main change")
        code, err = self.sync()
        self.assertEqual(code, 0, err)
        head = git(self.clone, "log", "-1", "--format=%an <%ae>|%cn|%P", f"origin/{cli.STAGING_BRANCH}")
        identity, committer, parents = head.split("|")
        self.assertEqual(identity, "sync-bot <sync-bot@users.noreply.github.com>")
        self.assertEqual(committer, "sync-bot")
        self.assertEqual(len(parents.split()), 2)
        self.assertEqual(self.github.calls, [])

    def test_conflict_opens_sync_pr(self):
        self.push(cli.STAGING_BRANCH, "shared.txt", "staging edit")
        self.push(cli.MAIN_BRANCH, "shared.txt", "main edit")
        code, _ = self.sync()
        self.assertEqual(code, 1)
        self.assertEqual([c[0] for c in self.github.calls], ["create_pr"])

    def test_conflict_detected_without_english_diagnostic(self):
        self.push(cli.STAGING_BRANCH, "shared.txt", "staging edit")
        self.push(cli.MAIN_BRANCH, "shared.txt", "main edit")
        real_run = subprocess.run

        def localized(cmd, *args, **kwargs):
            result = real_run(cmd, *args, **kwargs)
            if cmd[:2] == ["git", "merge"] and "--no-ff" in cmd:
                result.stdout, result.stderr = "CONFLIT (contenu) : conflit de fusion dans shared.txt\n", ""
            return result

        with mock.patch.object(cli.subprocess, "run", side_effect=localized):
            code, _ = self.sync()
        self.assertEqual(code, 1)
        self.assertEqual([c[0] for c in self.github.calls], ["create_pr"])

    def test_non_conflict_merge_failure_fails_without_sync_pr(self):
        self.push(cli.MAIN_BRANCH, "main.txt", "main change")
        with mock.patch.dict(os.environ, {"STAGING_GIT_NAME": "", "STAGING_GIT_EMAIL": "", "GIT_AUTHOR_NAME": "",
                                          "GIT_COMMITTER_NAME": "", "GIT_AUTHOR_EMAIL": "", "GIT_COMMITTER_EMAIL": ""}), \
                mock.patch.object(cli, "DEFAULT_GIT_NAME", ""), mock.patch.object(cli, "DEFAULT_GIT_EMAIL", ""):
            code, err = self.sync()
        self.assertEqual(code, 2)
        self.assertIn("git merge failed without conflicts", err)
        self.assertEqual(self.github.calls, [])

    def test_unexpanded_ado_macro_falls_back_to_default_identity(self):
        with mock.patch.dict(os.environ, {"STAGING_GIT_NAME": "$(STAGING_GIT_NAME)"}):
            env = cli._git_env()
        self.assertEqual(env["GIT_AUTHOR_NAME"], cli.DEFAULT_GIT_NAME)
        self.assertEqual(env["GIT_COMMITTER_EMAIL"], "sync-bot@users.noreply.github.com")


TUESDAY_0900_IST = datetime(2026, 12, 15, 3, 30, tzinfo=timezone.utc)


class PromotionBranchTests(unittest.TestCase):
    """promotion-cut, validation-finish and the monitor's refresh against a local origin (main and staging)."""

    cli = ValidationFlowTests.cli
    plan = ValidationFlowTests.plan
    finish = ValidationFlowTests.finish

    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        root = Path(self.tmp.name)
        self.repo, self.origin, self.state_dir = root / "repo", root / "origin.git", root / "state"
        self.repo.mkdir()
        git(self.repo, "init", "-q", "-b", cli.MAIN_BRANCH)
        git(self.repo, "config", "user.email", "t@example.com")
        git(self.repo, "config", "user.name", "t")
        self.base = commit(self.repo, "shared.txt", "base")
        git(self.repo, "branch", cli.STAGING_BRANCH)
        git(root, "init", "-q", "--bare", str(self.origin))
        git(self.repo, "remote", "add", "origin", str(self.origin))
        git(self.repo, "push", "-q", "origin", cli.MAIN_BRANCH, cli.STAGING_BRANCH)
        self.store = FileStore(self.state_dir)
        self.store.create("state", "pipeline", PipelineState().to_dict())
        env = {"AGENT_STAGING_GIT_DIR": str(self.repo), "GITHUB_STEP_SUMMARY": ""}
        patcher = mock.patch.dict(os.environ, env)
        patcher.start()
        self.addCleanup(patcher.stop)
        self.github, self.ado, self.teams = Recorder(), Recorder(), Recorder()
        clients = mock.patch.object(cli, "_clients", return_value=(self.github, self.ado, self.teams))
        clients.start()
        self.addCleanup(clients.stop)

    def on(self, branch, path, subject, body=""):
        git(self.repo, "checkout", "-q", branch)
        sha = commit(self.repo, path, subject, body)
        git(self.repo, "push", "-q", "origin", branch)
        return sha

    def merge(self, into, other, subject):
        git(self.repo, "checkout", "-q", into)
        git(self.repo, "merge", "-q", "--no-ff", "-m", subject, other)
        git(self.repo, "push", "-q", "origin", into)
        return git(self.repo, "rev-parse", "HEAD")

    def lkg(self, sha, stamp):
        tag = f"staging-lkg/{stamp}"
        self.store.create("lkg", tag, {"sha": sha, "tag": tag, "runId": stamp, "prs": [],
                                       "createdAt": f"{stamp[:4]}-{stamp[4:6]}-{stamp[6:8]}T00:00:00Z"})
        return tag

    def promoted(self, lkg_sha):
        self.store.create("promotions", "promote/old", {"pr": 500, "state": "merged", "lkgSha": lkg_sha,
                                                        "openedAt": "2026-12-01T03:00:00Z",
                                                        "mergedAt": "2026-12-02T03:00:00Z"})

    def cut(self):
        with mock.patch.object(cli, "now_utc", return_value=TUESDAY_0900_IST):
            return self.cli("promotion-cut")

    def opened(self):
        return [c for c in self.github.calls if c[0] == "create_pr"]

    def open_promotion(self):
        key, stored = next((k, s) for k, s in self.store.list("promotions") if s.value["state"] == "open")
        return key, stored.value

    def origin_head(self, branch):
        out = git(self.repo, "ls-remote", "origin", f"refs/heads/{branch}")
        self.assertTrue(out, f"{branch} was not pushed")
        return out.split()[0]

    def test_manifest_lists_only_staging_prs_since_the_last_promoted_lkg(self):
        self.on(cli.STAGING_BRANCH, "a.txt", "A (#101)")
        lkg1 = git(self.repo, "rev-parse", cli.STAGING_BRANCH)
        self.lkg(lkg1, "20261201-0000")
        self.on(cli.MAIN_BRANCH, "m1.txt", "Main one (#900)")
        # Sync before the promotion merged, then the promotion's true merge: main and staging criss-cross.
        self.merge(cli.STAGING_BRANCH, cli.MAIN_BRANCH, "Merge main into staging/agentic_signoff (1 commits)")
        self.merge(cli.MAIN_BRANCH, lkg1, "Merge pull request #500 from promote/old")
        self.promoted(lkg1)
        main_head = self.on(cli.MAIN_BRANCH, "m2.txt", "Main two (#901)")
        self.on(cli.STAGING_BRANCH, "b.txt", "B (#102)", "PR-Owner: @dev-b")
        self.on(cli.STAGING_BRANCH, "c.txt", "C (#103)")
        git(self.repo, "revert", "--no-edit", "HEAD")
        git(self.repo, "commit", "-q", "--amend", "-m", 'Revert "C (#103)" (#104)')
        git(self.repo, "push", "-q", "origin", cli.STAGING_BRANCH)
        lkg2 = git(self.repo, "rev-parse", "HEAD")
        tag2 = self.lkg(lkg2, "20261214-0000")

        code, out = self.cut()
        self.assertEqual(code, 0, out)
        key, promo = self.open_promotion()
        self.assertEqual([p["pr"] for p in promo["manifest"]["prs"]], [102])
        self.assertEqual(promo["authors"], ["dev-b"])
        self.assertEqual(promo["manifest"]["title"], "[Agent batch] 2026-12-14: B (#102)")
        requested = [c[1] for c in self.github.calls if c[0] == "request_reviewers"]
        self.assertEqual(requested[0][1][0], "dev-b")
        notes = [c[1] for c in self.github.calls if c[0] == "create_comment"]
        self.assertEqual([n[0] for n in notes], [102])
        self.assertTrue(notes[0][1].startswith("@dev-b your change #102 is included in promotion PR #1 "))
        head = self.origin_head(key)
        self.assertEqual(git(self.repo, "rev-list", "--parents", "-n", "1", head).split()[1:], [lkg2, main_head])
        self.assertEqual(git(self.repo, "log", "-1", "--format=%s", head), f"Merge main into promotion of {tag2}")
        self.assertEqual((promo["expectedHeadSha"], promo["lkgSha"]), (head, lkg2))
        git(self.repo, "fetch", "-q", "origin")
        self.assertEqual(git(self.repo, "diff", "--name-only", main_head, head).split(), ["b.txt"])
        _, _, kwargs = self.opened()[0]
        self.assertEqual((kwargs["head"], kwargs["base"], kwargs.get("draft", False)), (key, cli.MAIN_BRANCH, False))
        self.assertNotIn("create_ref", [c[0] for c in self.github.calls])

    def sync_only_lkg(self):
        self.on(cli.STAGING_BRANCH, "a.txt", "A (#101)")
        lkg1 = git(self.repo, "rev-parse", cli.STAGING_BRANCH)
        self.merge(cli.MAIN_BRANCH, lkg1, "Merge pull request #500 from promote/old")
        self.on(cli.MAIN_BRANCH, "m1.txt", "Main one (#900)")
        return lkg1, self.merge(cli.STAGING_BRANCH, cli.MAIN_BRANCH,
                                "Merge main into staging/agentic_signoff (2 commits)")

    def test_cut_skips_and_retires_an_lkg_that_adds_nothing_to_main(self):
        lkg1, synced = self.sync_only_lkg()
        self.promoted(lkg1)
        tag = self.lkg(synced, "20261214-0000")
        code, out = self.cut()
        self.assertEqual(code, 0)
        self.assertIn(f"nothing to promote: {tag} adds no changes to main", out)
        self.assertEqual(self.opened(), [])
        record = self.store.get("lkg", tag).value
        self.assertEqual((record["promotable"], record["notPromotableReason"]),
                         (False, f"nothing to promote: {tag} adds no changes to main"))

    def test_green_sync_only_run_creates_a_non_promotable_lkg(self):
        lkg1, synced = self.sync_only_lkg()
        self.store.update("state", "pipeline", lambda v: dict(v, lkgSha=lkg1))
        plan_path, _ = self.plan(synced)
        self.assertEqual(self.finish(plan_path, 1)[0], 0)
        (_, stored), = self.store.list("lkg")
        self.assertEqual((stored.value["sha"], stored.value["promotable"], stored.value["notPromotableReason"]),
                         (synced, False, "sync-only: no changes beyond main"))
        self.assertEqual(PipelineState.from_dict(self.store.get("state", "pipeline").value).lkgSha, synced)
        head = self.on(cli.STAGING_BRANCH, "b.txt", "B (#102)")
        plan_path, _ = self.plan(head)
        self.assertEqual(self.finish(plan_path, 2)[0], 0)
        self.assertTrue(next(s.value for _, s in self.store.list("lkg") if s.value["sha"] == head)["promotable"])

    def conflicting_cut(self):
        self.on(cli.STAGING_BRANCH, "shared.txt", "Staging edit (#101)")
        lkg = git(self.repo, "rev-parse", cli.STAGING_BRANCH)
        self.lkg(lkg, "20261214-0000")
        self.on(cli.MAIN_BRANCH, "shared.txt", "Main edit (#900)")
        self.assertEqual(self.cut()[0], 0)
        return lkg

    def test_conflict_with_main_opens_a_draft_on_the_lkg_that_is_never_merged(self):
        lkg = self.conflicting_cut()
        key, promo = self.open_promotion()
        self.assertEqual((self.origin_head(key), promo["expectedHeadSha"]), (lkg, lkg))
        _, _, kwargs = self.opened()[0]
        self.assertTrue(kwargs["draft"])
        self.assertIn("### Conflicts with main", kwargs["body"])
        self.assertIn("- `shared.txt`", kwargs["body"])
        self.assertIn("/promotion amend <reason>", kwargs["body"])
        self.assertEqual(promo["conflictsWithMain"], ["shared.txt"])

        self.github.get_pr = lambda number: {"number": 1, "state": "open", "merged": False, "draft": True,
                                             "mergeable": False, "mergeable_state": "dirty",
                                             "head": {"sha": lkg, "ref": key}, "merge_commit_sha": "m1"}
        self.github.list_approval_reviews = lambda number: [{"login": "a"}, {"login": "b"}]
        self.github.list_check_conclusions = lambda sha: {"license/cla": "success",
                                                          "WinUI-GitHub-PR (OneBranch)": "success"}
        self.github.unresolved_review_threads = lambda number: 0
        with mock.patch.object(cli, "now_utc", return_value=TUESDAY_0900_IST):
            self.assertEqual(self.cli("promotion-monitor")[0], 0)
        self.assertNotIn("merge_pr", [c[0] for c in self.github.calls])
        self.assertEqual(self.origin_head(key), lkg, "a draft with known conflicts is not refreshed")
        self.assertEqual([c for c in self.teams.calls if c[0] == "post_card"], [])

    def monitor_conflicting(self, key, head):
        self.github.get_pr = lambda number: {"number": 1, "state": "open", "merged": False, "draft": False,
                                             "mergeable": False, "mergeable_state": "dirty", "body": "Manifest",
                                             "head": {"sha": head, "ref": key}, "merge_commit_sha": None}
        self.github.list_approval_reviews = lambda number: []
        self.github.list_check_conclusions = lambda sha: {}
        with mock.patch.object(cli, "now_utc", return_value=datetime(2026, 12, 15, 6, 0, tzinfo=timezone.utc)):
            self.assertEqual(self.cli("promotion-monitor")[0], 0)

    def test_monitor_refreshes_a_conflicting_promotion_with_main_as_an_amendment(self):
        self.on(cli.STAGING_BRANCH, "a.txt", "A (#101)")
        self.lkg(git(self.repo, "rev-parse", cli.STAGING_BRANCH), "20261214-0000")
        self.assertEqual(self.cut()[0], 0)
        key, promo = self.open_promotion()
        first = promo["expectedHeadSha"]
        main_head = self.on(cli.MAIN_BRANCH, "m2.txt", "Main two (#901)")
        self.monitor_conflicting(key, first)
        head = self.origin_head(key)
        self.assertEqual(git(self.repo, "rev-list", "--parents", "-n", "1", head).split()[1:], [first, main_head])
        promo = self.store.get("promotions", key).value
        self.assertEqual((promo["expectedHeadSha"], promo["amendedAt"]), (head, "2026-12-15T06:00:00Z"))
        amendment = promo["amendments"][-1]
        self.assertEqual((amendment["actor"], amendment["reason"], amendment["fromSha"], amendment["toSha"]),
                         ("promotion-monitor", "refresh with main", first, head))
        body = next(c[1][1] for c in self.github.calls if c[0] == "update_pr_body")
        self.assertIn("refresh with main", body)
        self.assertNotIn("merge_pr", [c[0] for c in self.github.calls])

    def test_monitor_refresh_conflict_notifies_owners_once_and_stops_refreshing(self):
        self.on(cli.STAGING_BRANCH, "a.txt", "A (#101)")
        self.lkg(git(self.repo, "rev-parse", cli.STAGING_BRANCH), "20261214-0000")
        self.assertEqual(self.cut()[0], 0)
        key, promo = self.open_promotion()
        first = promo["expectedHeadSha"]
        self.on(cli.MAIN_BRANCH, "a.txt", "Main edits a (#902)")
        self.monitor_conflicting(key, first)
        self.assertEqual(self.origin_head(key), first)
        promo = self.store.get("promotions", key).value
        self.assertEqual((promo["refreshStopped"], promo.get("amendments")), (True, None))
        cards = [json.dumps(c[1]) for c in self.teams.calls if c[0] == "post_card"]
        self.assertEqual(len(cards), 1)
        self.assertIn("a.txt", cards[0])
        self.monitor_conflicting(key, first)
        self.assertEqual(len([c for c in self.teams.calls if c[0] == "post_card"]), 1)


if __name__ == "__main__":
    unittest.main()
