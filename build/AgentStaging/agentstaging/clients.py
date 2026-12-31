"""Thin urllib REST clients for GitHub, Azure DevOps and Teams.

Every client takes an injectable `opener` (defaults to `urllib.request.urlopen`) and a `dry_run` flag.
In dry-run mode mutating calls (POST/PUT/PATCH/DELETE) are recorded in `calls` and not sent; reads are
still sent so dry runs see real state. HTTP failures raise `ClientError` with the status code.
"""

import base64
import json
from urllib.error import HTTPError, URLError
from urllib.parse import quote, urlencode
import urllib.request

MUTATING = {"POST", "PUT", "PATCH", "DELETE"}


class ClientError(Exception):
    def __init__(self, status, message, url="", body=""):
        detail = f": {' '.join(str(body).split())[:300]}" if body else ""
        super().__init__(f"{status} {message} ({url}){detail}")
        self.status = status
        self.url = url
        self.body = body


class _Http:
    def __init__(self, headers, opener=None, dry_run=False, timeout=60):
        self.headers = headers
        self.opener = opener or urllib.request.urlopen
        self.dry_run = dry_run
        self.timeout = timeout
        self.calls = []

    def request(self, method, url, body=None, content_type="application/json", display_url=None, read_only=False):
        """`display_url` replaces `url` in `calls` and errors when the URL itself is a secret. `read_only` marks a POST
        that only reads (GraphQL queries), which is sent in dry-run mode too."""
        shown = display_url or url
        skip = self.dry_run and method in MUTATING and not read_only
        self.calls.append({"method": method, "url": shown, "body": body, "sent": not skip})
        if skip:
            return {"dryRun": True}
        data = None if body is None else json.dumps(body).encode("utf-8")
        headers = dict(self.headers)
        if data is not None:
            headers["Content-Type"] = content_type
        req = urllib.request.Request(url, data=data, method=method, headers=headers)
        try:
            with self.opener(req, timeout=self.timeout) as resp:
                raw = resp.read()
        except HTTPError as e:
            detail = e.read().decode("utf-8", "replace") if e.fp else ""
            raise ClientError(e.code, e.reason, shown, detail) from None if display_url else e
        except URLError as e:
            raise ClientError(0, str(e.reason), shown) from None if display_url else e
        if not raw:
            return None
        try:
            return json.loads(raw)
        except ValueError:
            return raw.decode("utf-8", "replace")


class GitHub:
    def __init__(self, token, repo, opener=None, dry_run=False, api="https://api.github.com"):
        # GitHub App installation tokens start with ghs_; PATs (and OAuth tokens) cannot create check runs.
        self.app_token = str(token or "").startswith("ghs_")
        self.repo = repo
        self.base = f"{api.rstrip('/')}/repos/{repo}"
        self.api = api.rstrip("/")
        self.http = _Http({
            "Authorization": f"Bearer {token}",
            "Accept": "application/vnd.github+json",
            "X-GitHub-Api-Version": "2022-11-28",
            "User-Agent": "winui-agent-staging",
        }, opener, dry_run)

    @property
    def calls(self):
        return self.http.calls

    def _paged(self, url):
        items, page = [], 1
        while True:
            sep = "&" if "?" in url else "?"
            batch = self.http.request("GET", f"{url}{sep}per_page=100&page={page}") or []
            items.extend(batch)
            if len(batch) < 100:
                return items
            page += 1

    def get_pr(self, number):
        return self.http.request("GET", f"{self.base}/pulls/{number}")

    def get_commit(self, sha):
        return self.http.request("GET", f"{self.base}/commits/{quote(sha, safe='')}")

    REVIEW_THREADS_QUERY = (
        "query($owner: String!, $name: String!, $number: Int!, $cursor: String) {"
        " repository(owner: $owner, name: $name) { pullRequest(number: $number) {"
        " reviewThreads(first: 100, after: $cursor) { pageInfo { hasNextPage endCursor } nodes { isResolved } } } } }")

    def unresolved_review_threads(self, number):
        """Number of unresolved review threads on a PR (GraphQL, every page). Raises ClientError when GitHub returns
        errors or no PR, so a caller can fail closed."""
        owner, name = self.repo.split("/", 1)
        unresolved, cursor = 0, None
        while True:
            result = self.http.request("POST", f"{self.api}/graphql", {
                "query": self.REVIEW_THREADS_QUERY,
                "variables": {"owner": owner, "name": name, "number": int(number), "cursor": cursor}},
                read_only=True) or {}
            if not isinstance(result, dict):
                result = {"errors": [str(result)[:200]]}
            pull = ((result.get("data") or {}).get("repository") or {}).get("pullRequest")
            if result.get("errors") or not pull:
                raise ClientError(0, f"review threads of #{number} unreadable", f"{self.api}/graphql",
                                  json.dumps(result.get("errors")))
            threads = pull.get("reviewThreads") or {}
            unresolved += sum(1 for t in threads.get("nodes") or [] if not t.get("isResolved"))
            page = threads.get("pageInfo") or {}
            if not page.get("hasNextPage"):
                return unresolved
            cursor = page.get("endCursor")

    def list_pr_files(self, number):
        return self._paged(f"{self.base}/pulls/{number}/files")

    def create_check_run(self, head_sha, name, conclusion=None, status=None, title="", summary="",
                         details_url=None):
        body = {"name": name, "head_sha": head_sha, "output": {"title": title, "summary": summary}}
        if conclusion and conclusion != "pending":
            body["status"], body["conclusion"] = "completed", conclusion
        else:
            body["status"] = status or "in_progress"
        if details_url:
            body["details_url"] = details_url
        return self.http.request("POST", f"{self.base}/check-runs", body)

    def create_status(self, sha, context, state, description="", target_url=None):
        body = {"state": state, "context": context, "description": (description or "")[:140]}
        if target_url:
            body["target_url"] = target_url
        return self.http.request("POST", f"{self.base}/statuses/{sha}", body)

    STATUS_FOR = {"success": "success", "neutral": "success", "skipped": "success", "failure": "failure",
                  "action_required": "failure", "cancelled": "error", "timed_out": "error", "pending": "pending",
                  "in_progress": "pending", "queued": "pending"}

    def publish_result(self, head_sha, name, conclusion=None, status=None, title="", summary="", details_url=None):
        """Check run with an App token; commit status (main's pattern) with a PAT or OAuth token.

        Statuses have no action_required: it is reported as failure with an "Action required" description.
        """
        if self.app_token:
            return self.create_check_run(head_sha, name, conclusion=conclusion, status=status, title=title,
                                         summary=summary, details_url=details_url)
        state = self.STATUS_FOR.get(conclusion or status or "pending", "pending")
        prefix = "Action required: " if conclusion == "action_required" else ""
        return self.create_status(head_sha, name, state, prefix + (title or summary), details_url)

    def list_issue_comments_since(self, since_iso, max_pages=5):
        """Comments updated at or after since_iso (GitHub's `since` filters on updated_at), oldest update first,
        capped at max_pages pages of 100 so an edit to an old comment can't trigger an unbounded scan."""
        items = []
        for page in range(1, max_pages + 1):
            batch = self.http.request("GET", f"{self.base}/issues/comments?sort=updated&direction=asc"
                                             f"&since={quote(since_iso, safe='')}&per_page=100&page={page}") or []
            items.extend(batch)
            if len(batch) < 100:
                break
        return items

    def create_comment(self, number, body):
        return self.http.request("POST", f"{self.base}/issues/{number}/comments", {"body": body})

    def add_labels(self, number, labels):
        return self.http.request("POST", f"{self.base}/issues/{number}/labels", {"labels": list(labels)})

    def get_ref(self, ref):
        return self.http.request("GET", f"{self.base}/git/ref/{quote(ref, safe='/')}")

    def create_ref(self, ref, sha):
        full = ref if ref.startswith("refs/") else f"refs/{ref}"
        return self.http.request("POST", f"{self.base}/git/refs", {"ref": full, "sha": sha})

    def update_ref(self, ref, sha, force=False):
        short = ref[len("refs/"):] if ref.startswith("refs/") else ref
        return self.http.request("PATCH", f"{self.base}/git/refs/{quote(short, safe='/')}",
                                 {"sha": sha, "force": force})

    def create_pr(self, title, head, base, body="", draft=False):
        return self.http.request("POST", f"{self.base}/pulls",
                                 {"title": title, "head": head, "base": base, "body": body, "draft": draft})

    def update_branch(self, number, expected_head_sha):
        return self.http.request("PUT", f"{self.base}/pulls/{number}/update-branch",
                                 {"expected_head_sha": expected_head_sha})

    def list_open_prs(self, base):
        return self._paged(f"{self.base}/pulls?state=open&base={quote(base, safe='')}")

    def merge_pr(self, number, sha, method="squash"):
        return self.http.request("PUT", f"{self.base}/pulls/{number}/merge", {"sha": sha, "merge_method": method})

    def request_reviewers(self, number, reviewers=(), team_reviewers=()):
        return self.http.request("POST", f"{self.base}/pulls/{number}/requested_reviewers",
                                 {"reviewers": list(reviewers), "team_reviewers": list(team_reviewers)})

    def list_team_members(self, org, slug):
        return self._paged(f"{self.api}/orgs/{org}/teams/{slug}/members")

    def compare(self, base, head):
        return self.http.request("GET", f"{self.base}/compare/{quote(base, safe='')}...{quote(head, safe='')}")

    def list_reviews(self, number):
        """Review objects of a PR, oldest first."""
        return self._paged(f"{self.base}/pulls/{number}/reviews")

    def list_approvals(self, number):
        """Logins whose latest review on the PR is APPROVED."""
        return sorted(a["login"] for a in self.list_approval_reviews(number))

    def list_approval_reviews(self, number):
        """{login, submittedAt} of each reviewer whose latest review on the PR is APPROVED."""
        latest = {}
        for review in self._paged(f"{self.base}/pulls/{number}/reviews"):
            if review.get("state") in ("APPROVED", "CHANGES_REQUESTED", "DISMISSED"):
                latest[review["user"]["login"]] = review
        return [{"login": login, "submittedAt": review.get("submitted_at") or ""}
                for login, review in sorted(latest.items()) if review["state"] == "APPROVED"]

    def update_pr_body(self, number, body):
        return self.http.request("PATCH", f"{self.base}/pulls/{number}", {"body": body})

    def list_check_conclusions(self, sha):
        """{check or status name: conclusion} for a commit; in-progress checks map to "pending"."""
        out = {}
        runs = self.http.request("GET", f"{self.base}/commits/{sha}/check-runs?per_page=100") or {}
        for run in runs.get("check_runs", []):
            out[run["name"]] = run.get("conclusion") or "pending"
        combined = self.http.request("GET", f"{self.base}/commits/{sha}/status") or {}
        for status in combined.get("statuses", []):
            out.setdefault(status["context"], {"success": "success", "pending": "pending"}.get(status["state"], "failure"))
        return out

    def close_pr(self, number):
        return self.http.request("PATCH", f"{self.base}/pulls/{number}", {"state": "closed"})

    def upsert_marked_comment(self, number, marker, body):
        """Create or edit the single PR comment that contains marker."""
        for comment in self._paged(f"{self.base}/issues/{number}/comments"):
            if marker in (comment.get("body") or ""):
                return self.http.request("PATCH", f"{self.base}/issues/comments/{comment['id']}", {"body": body})
        return self.create_comment(number, body)

    def set_actions_variable(self, name, value):
        try:
            return self.http.request("PATCH", f"{self.base}/actions/variables/{quote(name)}", {"name": name, "value": value})
        except ClientError as error:
            if error.status != 404:
                raise
            return self.http.request("POST", f"{self.base}/actions/variables", {"name": name, "value": value})


class AzureDevOps:
    API = "api-version=7.1"

    def __init__(self, org, project, token, opener=None, dry_run=False, host="https://dev.azure.com"):
        self.org = org
        self.project = project
        self.base = f"{host.rstrip('/')}/{quote(org)}/{quote(project)}/_apis"
        self.results_base = f"https://vstmr.dev.azure.com/{quote(org)}/{quote(project)}/_apis"
        auth = base64.b64encode(f":{token}".encode()).decode()
        self.http = _Http({"Authorization": f"Basic {auth}", "Accept": "application/json"}, opener, dry_run)

    @property
    def calls(self):
        return self.http.calls

    def create_work_item(self, type, patch):
        return self.http.request("POST", f"{self.base}/wit/workitems/${quote(type)}?{self.API}", patch,
                                 "application/json-patch+json")

    def update_work_item(self, id, patch):
        return self.http.request("PATCH", f"{self.base}/wit/workitems/{id}?{self.API}", patch,
                                 "application/json-patch+json")

    def get_build(self, build_id):
        return self.http.request("GET", f"{self.base}/build/builds/{build_id}?{self.API}")

    def list_builds(self, definition, branch, top=10):
        query = urlencode({"definitions": definition, "branchName": _branch_ref(branch), "$top": top,
                           "queryOrder": "queueTimeDescending"})
        result = self.http.request("GET", f"{self.base}/build/builds?{query}&{self.API}") or {}
        return result.get("value", []) if isinstance(result, dict) else result

    def list_builds_since(self, definition, min_time, top=1000):
        """Runs of a definition queued at or after `min_time` (ISO), oldest first."""
        query = urlencode({"definitions": definition, "minTime": min_time, "$top": top,
                           "queryOrder": "queueTimeAscending"})
        result = self.http.request("GET", f"{self.base}/build/builds?{query}&{self.API}") or {}
        return result.get("value", []) if isinstance(result, dict) else result

    def get_timeline(self, build_id):
        result = self.http.request("GET", f"{self.base}/build/builds/{build_id}/timeline?{self.API}") or {}
        return result.get("records", []) if isinstance(result, dict) else []

    def builds_with_jobs(self, definition, branch, top=5):
        """Builds for a branch with their job records, shaped for monitor.monitor_step."""
        runs = []
        for build in self.list_builds(definition, branch, top):
            jobs = [{"name": r.get("name", ""), "result": r.get("result") or r.get("state", ""),
                     "attempt": r.get("attempt", 1), "id": r.get("id"),
                     "issues": [i.get("message", "") for i in (r.get("issues") or [])]}
                    for r in self.get_timeline(build["id"]) if r.get("type") == "Job"]
            runs.append({"id": build["id"], "result": build.get("result") or build.get("status", ""),
                         "status": build.get("status", ""), "sourceVersion": build.get("sourceVersion", ""),
                         "finishTime": build.get("finishTime") or "",
                         "attempt": max([j["attempt"] for j in jobs] or [1]), "jobs": jobs,
                         "url": build.get("_links", {}).get("web", {}).get("href", "")})
        return runs

    def queue_build(self, definition, branch, parameters=None):
        body = {"definition": {"id": definition}, "sourceBranch": _branch_ref(branch)}
        if parameters:
            body["templateParameters"] = parameters
        return self.http.request("POST", f"{self.base}/build/builds?{self.API}", body)

    def retry_build_failed_jobs(self, build_id):
        return self.http.request("PATCH", f"{self.base}/build/builds/{build_id}?retry=true&{self.API}", {})

    def get_test_results(self, build_id, outcomes=("Failed",)):
        query = urlencode({"buildId": build_id, "outcomes": ",".join(outcomes)})
        result = self.http.request("GET", f"{self.results_base}/testresults/resultsbybuild?{query}"
                                          f"&api-version=7.1-preview.1") or {}
        return result.get("value", []) if isinstance(result, dict) else result


def _branch_ref(branch):
    return branch if branch.startswith("refs/") else f"refs/heads/{branch}"


class Teams:
    def __init__(self, webhook_url, opener=None, dry_run=False):
        self.webhook_url = webhook_url
        self.http = _Http({}, opener, dry_run)

    @property
    def calls(self):
        return self.http.calls

    def post_card(self, card):
        # No "contentUrl": the Teams Workflows webhook trigger validates the body and rejects null fields with 400.
        message = {"type": "message", "attachments": [
            {"contentType": "application/vnd.microsoft.card.adaptive", "content": card}]}
        # The webhook URL carries its signature, so it never appears in calls, errors or tracebacks.
        return self.http.request("POST", self.webhook_url, message, display_url="<teams webhook>")
