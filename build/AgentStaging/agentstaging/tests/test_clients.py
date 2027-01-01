import base64
import io
import json
from pathlib import Path
import sys
import unittest
from urllib.error import HTTPError

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))

from agentstaging.clients import AzureDevOps, ClientError, GitHub, Teams  # noqa: E402


class FakeResponse(io.BytesIO):
    status = 200


class FakeOpener:
    def __init__(self, responses=None):
        self.requests = []
        self.responses = list(responses or [])

    def __call__(self, req, timeout=None):
        body = json.loads(req.data) if req.data else None
        self.requests.append({"method": req.get_method(), "url": req.full_url, "body": body,
                              "headers": {k.lower(): v for k, v in req.header_items()}})
        result = self.responses.pop(0) if self.responses else {}
        if isinstance(result, Exception):
            raise result
        return FakeResponse(b"" if result is None else json.dumps(result).encode())


def gh(responses=None, dry_run=False):
    opener = FakeOpener(responses)
    return GitHub("tok", "microsoft/microsoft-ui-xaml", opener=opener, dry_run=dry_run), opener


BASE = "https://api.github.com/repos/microsoft/microsoft-ui-xaml"


class GitHubTests(unittest.TestCase):
    def test_approval_reviews_carry_the_latest_approval_time(self):
        reviews = [{"user": {"login": "a"}, "state": "APPROVED", "submitted_at": "2026-12-11T01:00:00Z"},
                   {"user": {"login": "b"}, "state": "APPROVED", "submitted_at": "2026-12-11T01:00:00Z"},
                   {"user": {"login": "a"}, "state": "COMMENTED", "submitted_at": "2026-12-11T02:00:00Z"},
                   {"user": {"login": "a"}, "state": "APPROVED", "submitted_at": "2026-12-11T03:00:00Z"},
                   {"user": {"login": "b"}, "state": "DISMISSED", "submitted_at": "2026-12-11T01:00:00Z"}]
        client, _ = gh([reviews])
        self.assertEqual(client.list_approval_reviews(9), [{"login": "a", "submittedAt": "2026-12-11T03:00:00Z"}])

    def test_unresolved_review_threads_pages_graphql_and_reads_in_dry_run(self):
        def page(resolved, more, cursor=None):
            return {"data": {"repository": {"pullRequest": {"reviewThreads": {
                "pageInfo": {"hasNextPage": more, "endCursor": cursor},
                "nodes": [{"isResolved": r} for r in resolved]}}}}}

        client, opener = gh([page([True, False], True, "c1"), page([False], False)], dry_run=True)
        self.assertEqual(client.unresolved_review_threads(9), 2)
        first, second = opener.requests
        self.assertEqual((first["method"], first["url"]), ("POST", "https://api.github.com/graphql"))
        self.assertEqual(first["body"]["variables"], {"owner": "microsoft", "name": "microsoft-ui-xaml", "number": 9,
                                                      "cursor": None})
        self.assertEqual(second["body"]["variables"]["cursor"], "c1")

    def test_unresolved_review_threads_fail_on_graphql_errors(self):
        client, _ = gh([{"errors": [{"message": "Resource not accessible"}]}])
        with self.assertRaises(ClientError):
            client.unresolved_review_threads(9)
        client, _ = gh([{"data": {"repository": {"pullRequest": None}}}])
        with self.assertRaises(ClientError):
            client.unresolved_review_threads(9)

    def test_get_pr_and_headers(self):
        client, opener = gh([{"number": 5}])
        self.assertEqual(client.get_pr(5), {"number": 5})
        req = opener.requests[0]
        self.assertEqual((req["method"], req["url"]), ("GET", f"{BASE}/pulls/5"))
        self.assertEqual(req["headers"]["authorization"], "Bearer tok")
        self.assertEqual(req["headers"]["accept"], "application/vnd.github+json")

    def test_list_pr_files_paginates(self):
        client, opener = gh([[{"filename": str(i)} for i in range(100)], [{"filename": "last"}]])
        self.assertEqual(len(client.list_pr_files(7)), 101)
        self.assertEqual([r["url"] for r in opener.requests],
                         [f"{BASE}/pulls/7/files?per_page=100&page=1", f"{BASE}/pulls/7/files?per_page=100&page=2"])

    def test_check_runs(self):
        client, opener = gh()
        client.create_check_run("abc", "agent-review", conclusion="failure", title="T", summary="S")
        client.create_check_run("abc", "agent-review", conclusion="pending", title="T")
        done, pending = opener.requests
        self.assertEqual((done["method"], done["url"]), ("POST", f"{BASE}/check-runs"))
        self.assertEqual(done["body"], {"name": "agent-review", "head_sha": "abc", "status": "completed",
                                        "conclusion": "failure", "output": {"title": "T", "summary": "S"}})
        self.assertEqual(pending["body"]["status"], "in_progress")
        self.assertNotIn("conclusion", pending["body"])

    def test_mutations(self):
        client, opener = gh()
        client.create_comment(3, "hi")
        client.add_labels(3, ["a", "b"])
        client.create_ref("tags/lkg/1", "s1")
        client.update_ref("refs/heads/staging/agentic_signoff", "s2", force=True)
        client.create_pr("T", "promote/1", "main", "B")
        client.merge_pr(4, "s3", "merge")
        client.request_reviewers(4, ["alice"], ["tm-winui"])
        got = [(r["method"], r["url"], r["body"]) for r in opener.requests]
        self.assertEqual(got, [
            ("POST", f"{BASE}/issues/3/comments", {"body": "hi"}),
            ("POST", f"{BASE}/issues/3/labels", {"labels": ["a", "b"]}),
            ("POST", f"{BASE}/git/refs", {"ref": "refs/tags/lkg/1", "sha": "s1"}),
            ("PATCH", f"{BASE}/git/refs/heads/staging/agentic_signoff", {"sha": "s2", "force": True}),
            ("POST", f"{BASE}/pulls", {"title": "T", "head": "promote/1", "base": "main", "body": "B", "draft": False}),
            ("PUT", f"{BASE}/pulls/4/merge", {"sha": "s3", "merge_method": "merge"}),
            ("POST", f"{BASE}/pulls/4/requested_reviewers", {"reviewers": ["alice"], "team_reviewers": ["tm-winui"]}),
        ])

    def test_reads(self):
        client, opener = gh([{"object": {}}, [{"login": "a"}], {"status": "ahead"}])
        client.get_ref("heads/staging/agentic_signoff")
        self.assertEqual(client.list_team_members("microsoft", "tm-winui"), [{"login": "a"}])
        client.compare("lkg/1", "staging/agentic_signoff")
        self.assertEqual([r["url"] for r in opener.requests], [
            f"{BASE}/git/ref/heads/staging/agentic_signoff",
            "https://api.github.com/orgs/microsoft/teams/tm-winui/members?per_page=100&page=1",
            f"{BASE}/compare/lkg%2F1...staging%2Fagentic_signoff",
        ])

    def test_http_error_raises_client_error(self):
        err = HTTPError("u", 422, "Unprocessable", {}, io.BytesIO(b'{"message":"bad"}'))
        client, _ = gh([err])
        with self.assertRaises(ClientError) as ctx:
            client.create_comment(1, "x")
        self.assertEqual(ctx.exception.status, 422)
        self.assertIn("bad", ctx.exception.body)

    def test_dry_run_records_mutations_but_sends_reads(self):
        client, opener = gh([{"number": 1}], dry_run=True)
        self.assertEqual(client.merge_pr(1, "s", "squash"), {"dryRun": True})
        client.get_pr(1)
        self.assertEqual([r["method"] for r in opener.requests], ["GET"])
        self.assertEqual([(c["method"], c["sent"]) for c in client.calls], [("PUT", False), ("GET", True)])
        self.assertEqual(client.calls[0]["body"], {"sha": "s", "merge_method": "squash"})


class AzureDevOpsTests(unittest.TestCase):
    def setUp(self):
        self.opener = FakeOpener()
        self.ado = AzureDevOps("contoso", "WinUI Project", "pat", opener=self.opener)
        self.base = "https://dev.azure.com/contoso/WinUI%20Project/_apis"

    def test_work_items(self):
        patch = [{"op": "add", "path": "/fields/System.Title", "value": "x"}]
        self.ado.create_work_item("Task", patch)
        self.ado.update_work_item(42, patch)
        create, update = self.opener.requests
        self.assertEqual((create["method"], create["url"], create["body"]),
                         ("POST", f"{self.base}/wit/workitems/$Task?api-version=7.1", patch))
        self.assertEqual(create["headers"]["content-type"], "application/json-patch+json")
        self.assertEqual(create["headers"]["authorization"], "Basic " + base64.b64encode(b":pat").decode())
        self.assertEqual((update["method"], update["url"]), ("PATCH", f"{self.base}/wit/workitems/42?api-version=7.1"))

    def test_builds(self):
        self.opener.responses = [{"id": 1}, {"value": [{"id": 2}]}, {"id": 3}, {}, {"value": [{"outcome": "Failed"}]}]
        self.ado.get_build(1)
        self.assertEqual(self.ado.list_builds(1234, "staging/agentic_signoff", top=5), [{"id": 2}])
        self.ado.queue_build(77, "refs/heads/main", {"sha": "abc"})
        self.ado.retry_build_failed_jobs(9)
        self.assertEqual(self.ado.get_test_results(9), [{"outcome": "Failed"}])
        r = self.opener.requests
        self.assertEqual(r[0]["url"], f"{self.base}/build/builds/1?api-version=7.1")
        self.assertEqual(r[1]["url"], f"{self.base}/build/builds?definitions=1234&branchName=refs%2Fheads%2F"
                                      "staging%2Fagentic_signoff&%24top=5&queryOrder=queueTimeDescending&api-version=7.1")
        self.assertEqual((r[2]["method"], r[2]["body"]), ("POST", {"definition": {"id": 77}, "sourceBranch": "refs/heads/main",
                                                                   "templateParameters": {"sha": "abc"}}))
        self.assertEqual((r[3]["method"], r[3]["url"]), ("PATCH", f"{self.base}/build/builds/9?retry=true&api-version=7.1"))
        self.assertEqual(r[4]["url"], "https://vstmr.dev.azure.com/contoso/WinUI%20Project/_apis/testresults/"
                                      "resultsbybuild?buildId=9&outcomes=Failed&api-version=7.1-preview.1")

    def test_dry_run_and_errors(self):
        ado = AzureDevOps("o", "p", "t", opener=self.opener, dry_run=True)
        ado.queue_build(1, "main")
        self.assertEqual(self.opener.requests, [])
        self.assertEqual(ado.calls[0]["url"], "https://dev.azure.com/o/p/_apis/build/builds?api-version=7.1")
        self.opener.responses = [HTTPError("u", 404, "Not Found", {}, None)]
        with self.assertRaises(ClientError) as ctx:
            self.ado.get_build(5)
        self.assertEqual(ctx.exception.status, 404)


class TeamsTests(unittest.TestCase):
    def test_post_card_wraps_adaptive_card(self):
        opener = FakeOpener([None])
        Teams("https://hook", opener=opener).post_card({"type": "AdaptiveCard"})
        req = opener.requests[0]
        self.assertEqual((req["method"], req["url"]), ("POST", "https://hook"))
        self.assertEqual(req["body"]["attachments"][0]["contentType"], "application/vnd.microsoft.card.adaptive")
        self.assertEqual(req["body"]["attachments"][0]["content"], {"type": "AdaptiveCard"})
        self.assertNotIn("contentUrl", req["body"]["attachments"][0])

    def test_error_hides_webhook_url_and_shows_response(self):
        secret = "https://hook.example/invoke?sig=SECRETSIG"
        opener = FakeOpener([HTTPError(secret, 400, "Bad Request", {}, io.BytesIO(b'{"error":"InvalidRequestContent"}'))])
        teams = Teams(secret, opener=opener)
        with self.assertRaises(ClientError) as ctx:
            teams.post_card({"type": "AdaptiveCard"})
        message = str(ctx.exception)
        self.assertNotIn("SECRETSIG", message)
        self.assertIn("InvalidRequestContent", message)
        self.assertIsNone(ctx.exception.__cause__)
        self.assertNotIn("SECRETSIG", str(teams.calls))

    def test_dry_run(self):
        opener = FakeOpener()
        teams = Teams("https://hook", opener=opener, dry_run=True)
        teams.post_card({"type": "AdaptiveCard"})
        self.assertEqual(opener.requests, [])
        self.assertEqual(len(teams.calls), 1)


if __name__ == "__main__":
    unittest.main()
