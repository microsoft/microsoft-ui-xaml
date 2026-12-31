from datetime import datetime, timedelta, timezone
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))

from agentstaging import controller  # noqa: E402
from agentstaging.models import PipelineState, ValidationRun  # noqa: E402

NOW = datetime(2026, 12, 11, 4, 0, tzinfo=timezone.utc)
OWNERS = {"roles": {"pipelineOwner": "@microsoft/tm-winui"},
          "failurePolicy": {"consecutiveFailuresToStall": 3, "createAdoTaskOnFailure": True}}
GREEN = {"build": "pass", "bvt": "pass", "changeTests": "pass"}


def fail(failure_type, n=1):
    return ValidationRun(runId=f"r{n}", sha=f"s{n}", lkgSha="lkg", result="fail", failureType=failure_type)


def green(n=9):
    return ValidationRun(runId=f"r{n}", sha=f"s{n}", lkgSha="lkg", result="pass",
                         legs={"x64fre": dict(GREEN), "arm64fre": dict(GREEN)},
                         finishedAt="2026-12-11T04:00:00Z")


def types(actions):
    return [a["type"] for a in actions]


def drive(kinds, owners=OWNERS):
    state, history = PipelineState(), []
    for i, kind in enumerate(kinds, 1):
        state, actions = controller.on_run_finished(state, fail(kind, i), owners)
        history.append(actions)
    return state, history


class FailureLadderTests(unittest.TestCase):
    def test_product_ladder_freeze_revert_stall(self):
        state, (a1, a2, a3) = drive(["test", "build", "test"])
        self.assertEqual(types(a1), ["freeze", "culprit-search", "notify", "create-ado-task"])
        self.assertIn("revert", types(a2))
        self.assertTrue(next(a for a in a2 if a["type"] == "revert")["approvalRequired"])
        self.assertNotIn("revert", types(a3))
        self.assertIn("disable-schedule", types(a3))
        self.assertEqual(a3[-1]["stage"], "stalled")
        self.assertEqual((state.consecutiveFailures, state.frozen, state.stalled), (3, True, True))

    def test_infra_never_freezes_or_blames(self):
        state, (a1, a2) = drive(["infra", "infra"])
        for actions in (a1, a2):
            self.assertEqual(types(actions), ["notify", "create-ado-task"])
        self.assertEqual(a1[1]["tags"], ["staging-break", "infra"])
        self.assertFalse(state.frozen)
        self.assertEqual(state.consecutiveFailures, 2)

    def test_mixed_streak_stalls_at_three(self):
        state, (a1, a2, a3) = drive(["infra", "test", "infra"])
        self.assertIn("freeze", types(a2))
        self.assertIn("disable-schedule", types(a3))
        self.assertTrue(state.stalled)

    def test_infra_then_product_freezes_first(self):
        _, (_, a2) = drive(["infra", "build"])
        self.assertIn("freeze", types(a2))
        self.assertNotIn("revert", types(a2))

    def test_unclassified_failure_is_classified(self):
        run = ValidationRun(runId="r", sha="s", lkgSha="l", result="fail", infraReason="Helix outage")
        _, actions = controller.on_run_finished(PipelineState(), run, OWNERS)
        self.assertNotIn("freeze", types(actions))

    def test_owner_config_drives_approval_and_stall(self):
        owners = {"phase": 3, "failurePolicy": {"consecutiveFailuresToStall": 4, "createAdoTaskOnFailure": False}}
        state, history = drive(["test", "test", "test"], owners)
        self.assertFalse(next(a for a in history[1] if a["type"] == "revert")["approvalRequired"])
        self.assertNotIn("create-ado-task", sum(map(types, history), []))
        self.assertFalse(state.stalled)


class RecoveryTests(unittest.TestCase):
    def test_pass_resets_and_tags_lkg(self):
        state, _ = drive(["test", "test"])
        state, actions = controller.on_run_finished(state, green(), OWNERS)
        self.assertEqual((state.consecutiveFailures, state.frozen), (0, False))
        self.assertEqual((state.lkgSha, state.lkgTag), ("s9", "staging-lkg/20261211-0400"))
        self.assertEqual(types(actions), ["tag-lkg", "resolve-incidents", "notify"])
        self.assertEqual(actions[-1]["stage"], "recovered")

    def test_pass_without_previous_failure_has_no_recovery_notice(self):
        _, actions = controller.on_run_finished(PipelineState(), green(), OWNERS)
        self.assertEqual(types(actions), ["tag-lkg", "resolve-incidents"])

    def test_pass_that_does_not_qualify_keeps_lkg(self):
        run = green()
        run.legs["x64fre"]["bvt"] = "skipped"
        state, actions = controller.on_run_finished(PipelineState(lkgSha="old"), run, OWNERS)
        self.assertEqual(state.lkgSha, "old")
        self.assertEqual(actions[0]["stage"], "lkg-not-qualified")

    def test_resume_and_input_not_mutated(self):
        stalled, _ = drive(["test", "test", "test"])
        resumed = controller.resume(stalled)
        self.assertEqual((resumed.stalled, resumed.consecutiveFailures), (False, 0))
        self.assertTrue(stalled.stalled)


class ShouldRunTests(unittest.TestCase):
    def test_gates(self):
        state = PipelineState(lastValidatedSha="h1")
        self.assertEqual(controller.should_run(state, "h2", NOW)[0], True)
        self.assertEqual(controller.should_run(state, "h1", NOW)[0], False)
        self.assertEqual(controller.should_run(state, "h1", NOW, force=True)[0], True)
        killed = controller.set_kill_switch(state, True, "incident")
        ok, reason = controller.should_run(killed, "h2", NOW, force=True)
        self.assertFalse(ok)
        self.assertIn("incident", reason)
        self.assertTrue(controller.should_run(controller.set_kill_switch(killed, False, ""), "h2", NOW)[0])
        self.assertFalse(controller.should_run(PipelineState(stalled=True), "h2", NOW, force=True)[0])


if __name__ == "__main__":
    unittest.main()


class BaselinePendingTests(unittest.TestCase):
    def pending(self, n):
        run = fail("test", n)
        run.baselinePending = True
        return run

    def test_held_by_default_without_stalling(self):
        state = PipelineState(consecutiveFailures=2)
        state, actions = controller.on_run_finished(state, self.pending(3), OWNERS)
        self.assertTrue(state.frozen)
        self.assertIn("culprit-search", types(actions))
        self.assertFalse(state.stalled)
        self.assertNotIn("disable-schedule", types(actions))

    def test_not_frozen_when_the_policy_does_not_hold(self):
        owners = dict(OWNERS, failurePolicy=dict(OWNERS["failurePolicy"], holdWhileBaselinePending=False))
        state, actions = controller.on_run_finished(PipelineState(), self.pending(1), owners)
        self.assertFalse(state.frozen)
        self.assertNotIn("freeze", types(actions))
        self.assertIn("culprit-search", types(actions))

    def test_a_second_pending_run_while_frozen_proposes_no_revert(self):
        state, _ = controller.on_run_finished(PipelineState(), self.pending(1), OWNERS)
        state, actions = controller.on_run_finished(state, self.pending(2), OWNERS)
        self.assertNotIn("revert", types(actions))

