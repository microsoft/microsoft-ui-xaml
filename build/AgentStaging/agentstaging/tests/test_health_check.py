from pathlib import Path
import os
import sys
import tempfile
import unittest
from unittest import mock

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))

from agentstaging import cli, clients  # noqa: E402
from agentstaging.store import FileStore  # noqa: E402


class HealthCheckTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.store = f"file:{self.tmp.name}"

    def run_cli(self, checks, env):
        with mock.patch.dict(os.environ, env, clear=False):
            for name in ("TEAMS_WEBHOOK_URL", "GATEKEEPER_TOKEN", "GITHUB_TOKEN"):
                if name not in env:
                    os.environ.pop(name, None)
            return cli.main(["--store", self.store, "health-check", "--checks", checks, "--url", "https://run/1"])

    def test_teams_posts_card_and_store_round_trips(self):
        with mock.patch.object(clients.Teams, "post_card") as post:
            code = self.run_cli("teams,store", {"TEAMS_WEBHOOK_URL": "https://hook"})
        self.assertEqual(code, 0)
        card = post.call_args.args[0]
        self.assertEqual(card["body"][0]["text"], "Agentic staging health check")
        self.assertEqual(card["actions"][0]["url"], "https://run/1")
        self.assertEqual(FileStore(self.tmp.name).get("health", "last").value["runUrl"], "https://run/1")

    def test_placeholder_webhook_fails_without_posting(self):
        with mock.patch.object(clients.Teams, "post_card") as post:
            code = self.run_cli("teams", {"TEAMS_WEBHOOK_URL": "<from WI-04>"})
        self.assertEqual(code, 1)
        post.assert_not_called()

    def test_every_check_reported_when_one_fails(self):
        with mock.patch.object(clients.GitHub, "get_ref", side_effect=clients.ClientError(404, "missing")), \
                mock.patch("builtins.print") as printed:
            code = self.run_cli("github,store", {"GATEKEEPER_TOKEN": "t"})
        self.assertEqual(code, 1)
        summary = printed.call_args_list[-1].args[0]
        self.assertIn("github: FAILED", summary)
        self.assertIn("store: OK", summary)

    def test_unknown_check_is_usage_error(self):
        self.assertEqual(self.run_cli("teams,bogus", {}), 2)


if __name__ == "__main__":
    unittest.main()
