import base64
from datetime import datetime, timezone
import json
from pathlib import Path
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))

from agentstaging import config, dashboard_api  # noqa: E402
from agentstaging.models import PipelineState  # noqa: E402
from agentstaging.store import FileStore  # noqa: E402

NOW = datetime(2026, 12, 11, 10, 0, tzinfo=timezone.utc)
TEAM = "@microsoft/tm-winui"


def principal(login, provider="github"):
    return base64.b64encode(json.dumps({"identityProvider": provider, "userDetails": login}).encode()).decode()


class DashboardTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.store = FileStore(self.tmp.name)
        self.owners = config.load_owners()
        self.teams = {TEAM: {"alice", "neerajmsgithub"}}

    def tearDown(self):
        self.tmp.cleanup()

    def test_status_reports_stalled_and_open_incidents_only(self):
        self.store.create("state", "pipeline", PipelineState(stalled=True, consecutiveFailures=3).to_dict())
        self.store.create("incidents", "INC-1", {"id": "INC-1", "state": "open", "culprits": [12], "suspects": [12, 13]})
        self.store.create("incidents", "INC-0", {"id": "INC-0", "state": "resolved", "culprits": [5]})
        status = dashboard_api.build_status(self.store, NOW)
        self.assertEqual(status["health"], "stalled")
        self.assertEqual([i["id"] for i in status["openIncidents"]], ["INC-1"])
        self.assertEqual(status["culpritPrs"], [12])

    def test_status_on_empty_store_is_healthy(self):
        status = dashboard_api.build_status(self.store, NOW)
        self.assertEqual(status["health"], "healthy")
        self.assertIsNone(status["lkg"])

    def test_principal_must_be_github(self):
        self.assertEqual(dashboard_api.parse_principal(principal("alice")), "alice")
        self.assertIsNone(dashboard_api.parse_principal(principal("alice", "aad")))
        self.assertIsNone(dashboard_api.parse_principal("not-base64!"))
        self.assertIsNone(dashboard_api.parse_principal(""))

    def test_control_requires_reason_and_confirmation(self):
        with self.assertRaises(ValueError):
            dashboard_api.control_to_command({"control": "resume", "reason": "", "confirm": True})
        with self.assertRaises(ValueError):
            dashboard_api.control_to_command({"control": "resume", "reason": "fixed build", "confirm": False})
        self.assertEqual(dashboard_api.control_to_command({"control": "interval", "hours": 2, "reason": "load",
                                                           "confirm": True}), "/staging interval 2 load")

    def test_unauthenticated_command_is_rejected(self):
        code, _ = dashboard_api.handle_command(self.store, None, {"control": "resume", "reason": "x", "confirm": True},
                                               self.teams, self.owners, NOW)
        self.assertEqual(code, 401)

    def test_non_member_is_denied_and_audited(self):
        code, _ = dashboard_api.handle_command(self.store, "mallory",
                                               {"control": "resume", "reason": "trying", "confirm": True},
                                               self.teams, self.owners, NOW)
        self.assertEqual(code, 403)
        audit = [s.value for _, s in self.store.list("audit")]
        self.assertEqual(audit[-1]["result"], "denied")

    def test_member_resume_clears_stall(self):
        self.store.create("state", "pipeline", PipelineState(stalled=True, consecutiveFailures=3).to_dict())
        code, body = dashboard_api.handle_command(self.store, "alice",
                                                  {"control": "resume", "reason": "build fixed", "confirm": True},
                                                  self.teams, self.owners, NOW)
        self.assertEqual(code, 200, body)
        state = PipelineState.from_dict(self.store.get("state", "pipeline").value)
        self.assertFalse(state.stalled)
        self.assertEqual(state.consecutiveFailures, 0)

    def test_kill_switch_off_needs_accountable_owner(self):
        self.store.create("state", "pipeline", PipelineState(killSwitch=True).to_dict())
        code, _ = dashboard_api.handle_command(self.store, "alice",
                                               {"control": "kill-switch-off", "reason": "all clear", "confirm": True},
                                               self.teams, self.owners, NOW)
        self.assertEqual(code, 403)
        code, _ = dashboard_api.handle_command(self.store, self.owners["accountable"],
                                               {"control": "kill-switch-off", "reason": "all clear", "confirm": True},
                                               self.teams, self.owners, NOW)
        self.assertEqual(code, 200)


if __name__ == "__main__":
    unittest.main()
