from datetime import datetime, timezone
from pathlib import Path
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))

from agentstaging import config, dashboard_api  # noqa: E402
from agentstaging.store import FileStore  # noqa: E402

NOW = datetime(2026, 12, 11, 10, 0, tzinfo=timezone.utc)
TEAM = "@microsoft/tm-winui"


class CommentCommandTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.store = FileStore(self.tmp.name)
        self.owners = config.load_owners()
        self.teams = {TEAM: {"alice", "neerajmsgithub"}}

    def tearDown(self):
        self.tmp.cleanup()

    def payload(self, body, login="alice", pr=True):
        issue = {"number": 77}
        if pr:
            issue["pull_request"] = {"url": "x"}
        return {"action": "created", "repository": {"full_name": "microsoft/microsoft-ui-xaml"},
                "comment": {"body": body, "user": {"login": login, "type": "User"}}, "issue": issue}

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
