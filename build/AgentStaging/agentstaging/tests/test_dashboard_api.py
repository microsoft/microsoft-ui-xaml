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


class WebhookTests(DashboardTests):
    def payload(self, body, login="alice", pr=True):
        issue = {"number": 77}
        if pr:
            issue["pull_request"] = {"url": "x"}
        return {"action": "created", "repository": {"full_name": "microsoft/microsoft-ui-xaml"},
                "comment": {"body": body, "user": {"login": login, "type": "User"}}, "issue": issue}

    def test_signature_verification(self):
        import hashlib
        import hmac

        body = b'{"a":1}'
        good = "sha256=" + hmac.new(b"s3cret", body, hashlib.sha256).hexdigest()
        self.assertTrue(dashboard_api.verify_webhook_signature("s3cret", body, good))
        self.assertFalse(dashboard_api.verify_webhook_signature("s3cret", body + b" ", good))
        self.assertFalse(dashboard_api.verify_webhook_signature("", body, good))

    def test_plain_comment_is_ignored(self):
        code, body = dashboard_api.handle_webhook(self.store, "issue_comment", self.payload("LGTM"),
                                                  self.teams, self.owners, NOW)
        self.assertEqual((code, body["ignored"]), (202, "no command"))

    def test_override_request_records_pr(self):
        payload = self.payload("/agent-review override false positive, see thread")
        payload["comment"]["id"] = 21
        code, body = dashboard_api.handle_webhook(self.store, "issue_comment", payload, self.teams, self.owners, NOW)
        self.assertEqual(code, 200, body)
        key, stored = self.store.list("requests")[0]
        self.assertEqual((stored.value["command"], stored.value["pr"]), ("agent-review.override", 77))
        # Queued, not applied: the monitor runs it later and the dashboard follows the request.
        claim = self.store.get("comments", "21").value
        self.assertEqual((claim["result"], claim["requestKey"]), ("queued", key))

    def test_other_repository_is_ignored(self):
        payload = self.payload("/staging resume fixed")
        payload["repository"]["full_name"] = "someone/fork"
        self.assertEqual(dashboard_api.handle_webhook(self.store, "issue_comment", payload, self.teams,
                                                      self.owners, NOW)[0], 202)

    def test_unauthorized_command_is_denied(self):
        code, body = dashboard_api.handle_webhook(self.store, "issue_comment", self.payload("/staging resume x", "eve"),
                                                  self.teams, self.owners, NOW)
        self.assertIn("denied", body)

    def test_outcome_is_recorded_on_the_comment_claim(self):
        denied = self.payload("/staging resume x", "eve")
        denied["comment"]["id"] = 11
        applied = self.payload("/staging resume fixed")
        applied["comment"]["id"] = 12
        for payload in (denied, applied):
            dashboard_api.handle_webhook(self.store, "issue_comment", payload, self.teams, self.owners, NOW)
        self.assertEqual(self.store.get("comments", "11").value["result"], "denied")
        self.assertEqual(self.store.get("comments", "12").value["result"], "ok")

    def test_a_failed_outcome_write_does_not_stop_the_command(self):
        payload = self.payload("/agent-review override false positive, see thread")
        payload["comment"]["id"] = 31
        real_update = self.store.update

        def failing_update(table, key, *args, **kwargs):
            if table == "comments":
                raise RuntimeError("store unavailable")
            return real_update(table, key, *args, **kwargs)

        self.store.update = failing_update
        code, body = dashboard_api.handle_webhook(self.store, "issue_comment", payload, self.teams, self.owners, NOW)
        self.assertEqual(code, 200, body)
        self.assertEqual(self.store.list("requests")[0][1].value["pr"], 77)
        self.assertNotIn("result", self.store.get("comments", "31").value)  # the row stays unconfirmed


if __name__ == "__main__":
    unittest.main()
