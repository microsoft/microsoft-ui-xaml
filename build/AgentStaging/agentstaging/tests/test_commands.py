from datetime import datetime, timezone
from pathlib import Path
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))

from agentstaging import audit  # noqa: E402
from agentstaging.commands import Command, apply_command, authorize, parse_command  # noqa: E402
from agentstaging.models import PipelineState  # noqa: E402
from agentstaging.store import FileStore  # noqa: E402

OWNERS = {
    "accountable": "neerajmsgithub",
    "roles": {"pipelineOwner": "@microsoft/tm-winui", "operator": "@microsoft/tm-winui",
              "killSwitchOwner": "@microsoft/tm-winui", "viewer": "@microsoft/tm-winui"},
}
TEAMS = {"tm-winui": {"Alice", "neerajmsgithub"}}
NOW = datetime(2026, 12, 11, 10, 0, tzinfo=timezone.utc)


class ParseTests(unittest.TestCase):
    def test_parses_each_command(self):
        cases = {
            "/agent-review override false positive": ("agent-review.override", [], "false positive"),
            "/agent-review override verifier timed out twice": ("agent-review.override", ["verifier"], "timed out twice"),
            "/agent-review resolve refute primary misread": ("agent-review.resolve", ["refute"], "primary misread"),
            "/approve-revert INC-7": ("approve-revert", ["INC-7"], ""),
            "/eject #123 breaks BVT": ("eject", ["123"], "breaks BVT"),
            "/reject not wanted": ("reject", [], "not wanted"),
            "/staging resume": ("staging.resume", [], ""),
            "/staging run-now": ("staging.run-now", [], ""),
            "/staging interval 4": ("staging.interval", ["4"], ""),
            "/staging kill-switch on bad merges": ("staging.kill-switch", ["on"], "bad merges"),
            "/staging rollback lkg broken": ("staging.rollback", [], "lkg broken"),
            "/lkg invalidate staging-lkg/2026-12-11 bad artifacts": ("lkg.invalidate", ["staging-lkg/2026-12-11"], "bad artifacts"),
            "/promotion resume": ("promotion.resume", [], ""),
            "/promotion promote": ("promotion.promote", [], ""),
            "/promotion amend review fixes from @bob": ("promotion.amend", [], "review fixes from @bob"),
        }
        for text, expected in cases.items():
            cmd = parse_command(text)
            self.assertIsNotNone(cmd, text)
            self.assertEqual((cmd.name, cmd.args, cmd.reason), expected, text)

    def test_rejects_malformed_and_missing_reasons(self):
        for text in ("/agent-review override", "/agent-review resolve maybe x", "/eject abc why",
                     "/eject 12", "/staging interval 5", "/staging interval 0", "/staging kill-switch on",
                     "/staging kill-switch maybe x", "/staging rollback", "/lkg invalidate tag",
                     "/staging dance", "/unknown", "please /staging resume", "/promotion amend", ""):
            self.assertIsNone(parse_command(text), text)

    def test_ignores_quotes_and_code_fences_but_finds_later_lines(self):
        self.assertIsNone(parse_command("> /staging resume"))
        self.assertIsNone(parse_command("```\n/staging resume\n```"))
        cmd = parse_command("Thanks.\n  /staging freeze\n")
        self.assertEqual(cmd.name, "staging.freeze")


class AuthorizeTests(unittest.TestCase):
    def test_operator_commands_need_team_membership(self):
        self.assertTrue(authorize(Command("staging.resume"), "alice", TEAMS, OWNERS)[0])
        ok, reason = authorize(Command("staging.resume"), "mallory", TEAMS, OWNERS)
        self.assertFalse(ok)
        self.assertIn("mallory", reason)

    def test_team_handle_resolves_by_full_slug(self):
        teams = {"@microsoft/tm-winui": {"bob"}}
        self.assertTrue(authorize(Command("eject", ["1"], "x"), "Bob", teams, OWNERS)[0])

    def test_kill_switch_on_by_owner_team_off_only_by_accountable(self):
        on, off = Command("staging.kill-switch", ["on"], "r"), Command("staging.kill-switch", ["off"], "r")
        self.assertTrue(authorize(on, "alice", TEAMS, OWNERS)[0])
        self.assertFalse(authorize(on, "mallory", TEAMS, OWNERS)[0])
        self.assertFalse(authorize(off, "alice", TEAMS, OWNERS)[0])
        self.assertTrue(authorize(off, "NeerajMSGitHub", TEAMS, OWNERS)[0])

    def test_empty_actor_denied(self):
        self.assertFalse(authorize(Command("staging.resume"), "", {"tm-winui": {""}}, OWNERS)[0])

    def test_promotion_amend_needs_a_pipeline_owner(self):
        amend = parse_command("/promotion amend review fixes")
        self.assertTrue(authorize(amend, "alice", TEAMS, OWNERS)[0])
        self.assertFalse(authorize(amend, "mallory", TEAMS, OWNERS)[0])


class ApplyTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.store = FileStore(self.tmp.name)

    def tearDown(self):
        self.tmp.cleanup()

    def state(self):
        return PipelineState.from_dict(self.store.get("state", "pipeline").value)

    def test_resume_clears_stall_and_counter(self):
        self.store.create("state", "pipeline", PipelineState(stalled=True, consecutiveFailures=3, frozen=True).to_dict())
        entry = apply_command(parse_command("/staging resume"), "alice", self.store, NOW)
        state = self.state()
        self.assertEqual((state.stalled, state.consecutiveFailures, state.frozen), (False, 0, True))
        self.assertEqual((entry.action, entry.actor, entry.at), ("staging.resume", "alice", "2026-12-11T10:00:00Z"))

    def test_state_commands_create_default_state(self):
        apply_command(parse_command("/staging interval 3"), "alice", self.store, NOW)
        self.assertEqual(self.state().validationIntervalHours, 3)
        apply_command(parse_command("/staging pause"), "alice", self.store, NOW)
        apply_command(parse_command("/staging freeze"), "alice", self.store, NOW)
        self.assertTrue(self.state().stalled and self.state().frozen)
        apply_command(parse_command("/staging unfreeze"), "alice", self.store, NOW)
        self.assertFalse(self.state().frozen)

    def test_kill_switch_and_promotion_resume(self):
        apply_command(parse_command("/staging kill-switch on runaway agent"), "alice", self.store, NOW)
        self.assertEqual((self.state().killSwitch, self.state().killSwitchReason), (True, "runaway agent"))
        apply_command(parse_command("/staging kill-switch off fixed"), "neerajmsgithub", self.store, NOW)
        self.assertEqual((self.state().killSwitch, self.state().killSwitchReason), (False, ""))
        self.store.update("state", "pipeline", lambda s: {**s, "promotionPaused": True, "promotionAttempts": 2})
        apply_command(parse_command("/promotion resume"), "alice", self.store, NOW)
        self.assertEqual((self.state().promotionPaused, self.state().promotionAttempts), (False, 0))

    def test_request_commands_are_queued_not_applied(self):
        entry = apply_command(parse_command("/eject #42 breaks layout"), "alice", self.store, NOW)
        requests = self.store.list("requests")
        self.assertEqual(len(requests), 1)
        request = requests[0][1].value
        self.assertEqual((request["command"], request["args"], request["reason"], request["status"]),
                         ("eject", ["42"], "breaks layout", "pending"))
        self.assertEqual(entry.details["requestKey"], requests[0][0])
        self.assertEqual(entry.target, "42")
        self.assertIsNone(self.store.get("state", "pipeline"))
        amend = apply_command(parse_command("/promotion amend review fixes"), "alice", self.store, NOW)
        request = self.store.get("requests", amend.details["requestKey"]).value
        self.assertEqual((request["command"], request["reason"], request["status"]),
                         ("promotion.amend", "review fixes", "pending"))
        self.assertIsNone(self.store.get("state", "pipeline"))

    def test_every_command_is_audited(self):
        apply_command(parse_command("/staging resume"), "alice", self.store, NOW)
        apply_command(parse_command("/approve-revert INC-1"), "alice", self.store, NOW)
        exported = audit.export(self.store, NOW, datetime(2026, 12, 12, tzinfo=timezone.utc))
        self.assertEqual([e["action"] for e in exported], ["staging.resume", "approve-revert"])

    def test_unknown_command_raises(self):
        with self.assertRaises(ValueError):
            apply_command(Command("staging.explode"), "alice", self.store, NOW)


if __name__ == "__main__":
    unittest.main()
