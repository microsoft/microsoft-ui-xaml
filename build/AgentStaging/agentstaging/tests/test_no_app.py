"""GitHub access without a GitHub App: commit statuses instead of check runs, comment polling instead of webhooks."""

from datetime import datetime, timezone
import json
from pathlib import Path
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))

from agentstaging import cli  # noqa: E402
from agentstaging.clients import GitHub  # noqa: E402
from agentstaging.store import FileStore  # noqa: E402

NOW = datetime(2026, 12, 11, 12, 0, tzinfo=timezone.utc)


class FakeResponse:
    def __init__(self, body):
        self.body = json.dumps(body).encode()

    def read(self):
        return self.body

    def __enter__(self):
        return self

    def __exit__(self, *args):
        return False


class Recorder:
    def __init__(self, responses=None):
        self.requests = []
        self.responses = responses or {}

    def __call__(self, request, timeout=None):
        self.requests.append((request.get_method(), request.full_url, json.loads(request.data) if request.data else None))
        for fragment, body in self.responses.items():
            if fragment in request.full_url:
                return FakeResponse(body)
        return FakeResponse({})


class PublishResultTests(unittest.TestCase):
    def test_app_token_creates_check_run(self):
        opener = Recorder()
        GitHub("ghs_app", "o/r", opener=opener).publish_result("abc", "winui-agent-review/primary",
                                                                conclusion="action_required", title="P2 findings")
        method, url, body = opener.requests[0]
        self.assertTrue(url.endswith("/check-runs"))
        self.assertEqual(body["conclusion"], "action_required")

    def test_pat_creates_commit_status_and_maps_action_required(self):
        opener = Recorder()
        GitHub("ghp_pat", "o/r", opener=opener).publish_result("abc", "winui-agent-review/primary",
                                                                conclusion="action_required", title="P2 findings")
        method, url, body = opener.requests[0]
        self.assertTrue(url.endswith("/statuses/abc"))
        self.assertEqual((body["state"], body["context"]), ("failure", "winui-agent-review/primary"))
        self.assertTrue(body["description"].startswith("Action required: "))

    def test_pat_pending_and_long_description(self):
        opener = Recorder()
        GitHub("github_pat_x", "o/r", opener=opener).publish_result("abc", "x", status="in_progress", title="y" * 300)
        body = opener.requests[0][2]
        self.assertEqual(body["state"], "pending")
        self.assertEqual(len(body["description"]), 140)


class CommentPollingTests(unittest.TestCase):
    def test_new_command_comments_become_requests_once(self):
        comments = [
            {"id": 11, "body": "LGTM", "created_at": "2026-12-11T11:50:00Z", "updated_at": "2026-12-11T11:50:00Z",
             "user": {"login": "alice", "type": "User"},
             "issue_url": "https://api.github.com/repos/o/r/issues/77", "html_url": "https://github.com/o/r/pull/77#c11"},
            {"id": 12, "body": "/agent-review override false positive on the lock", "created_at": "2026-12-11T11:55:00Z",
             "updated_at": "2026-12-11T11:55:00Z",
             "user": {"login": "alice", "type": "User"}, "issue_url": "https://api.github.com/repos/o/r/issues/77",
             "html_url": "https://github.com/o/r/pull/77#c12"},
        ]
        opener = Recorder({"/issues/comments": comments, "/teams/": [{"login": "alice"}]})
        github = GitHub("ghp_pat", "o/r", opener=opener)
        with tempfile.TemporaryDirectory() as tmp:
            store = FileStore(tmp)
            self.assertEqual(cli.poll_comment_commands(store, github, "o/r", NOW), 1)
            requests = [s.value for _, s in store.list("requests")]
            self.assertEqual((requests[0]["command"], requests[0]["pr"]), ("agent-review.override", 77))
            self.assertEqual(store.get("state", cli.COMMENT_CURSOR).value["since"], "2026-12-11T11:55:00Z")
            self.assertEqual(cli.poll_comment_commands(store, github, "o/r", NOW), 0, "already processed")
            self.assertEqual(len(store.list("requests")), 1)


    def test_old_comment_edited_after_polling_started_is_ignored(self):
        old = {"id": 5, "body": "/staging resume edited later", "created_at": "2026-01-01T00:00:00Z",
               "updated_at": "2026-12-11T11:58:00Z", "user": {"login": "alice", "type": "User"},
               "issue_url": "https://api.github.com/repos/o/r/issues/3", "html_url": "https://github.com/o/r/issues/3#c5"}
        github = GitHub("ghp_pat", "o/r", opener=Recorder({"/issues/comments": [old], "/teams/": [{"login": "alice"}]}))
        with tempfile.TemporaryDirectory() as tmp:
            store = FileStore(tmp)
            self.assertEqual(cli.poll_comment_commands(store, github, "o/r", NOW), 0)
            self.assertEqual(store.list("requests"), [])

    def test_webhook_and_poll_run_a_command_once(self):
        from agentstaging import config, dashboard_api

        comment = {"id": 21, "body": "/staging run-now after infra fix", "created_at": "2026-12-11T11:56:00Z",
                   "updated_at": "2026-12-11T11:56:00Z", "user": {"login": "alice", "type": "User"},
                   "issue_url": "https://api.github.com/repos/o/r/issues/9", "html_url": "https://github.com/o/r/pull/9#c21"}
        teams = {t: {"alice"} for t in {v for v in config.load_owners()["roles"].values() if str(v).startswith("@")}}
        with tempfile.TemporaryDirectory() as tmp:
            store = FileStore(tmp)
            payload = {"action": "created", "repository": {"full_name": "o/r"}, "comment": comment,
                       "issue": {"number": 9, "pull_request": {}}}
            self.assertEqual(dashboard_api.handle_webhook(store, "issue_comment", payload, teams,
                                                          config.load_owners(), NOW, repo="o/r")[0], 200)
            again = dashboard_api.handle_webhook(store, "issue_comment", payload, teams, config.load_owners(), NOW,
                                                 repo="o/r")
            self.assertEqual(again, (202, {"ignored": "already handled"}))
            github = GitHub("ghp_pat", "o/r", opener=Recorder({"/issues/comments": [comment], "/teams/": [{"login": "alice"}]}))
            cli.poll_comment_commands(store, github, "o/r", NOW)
            self.assertEqual(len(store.list("requests")), 1)


if __name__ == "__main__":
    unittest.main()
