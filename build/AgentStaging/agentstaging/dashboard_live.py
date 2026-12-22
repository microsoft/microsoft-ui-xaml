"""Live read model for the Staging Control Center (WI-55) from GitHub, Azure DevOps and git.

`dashboard_ado.py` renders it into the Azure DevOps "Agentic Staging" dashboard. The parsing and classification
functions are pure and unit tested; `LiveCollector` only reads (GitHub, Azure DevOps, the local git clone).
"""

import json
import re
import subprocess
from datetime import datetime, timedelta, timezone
from urllib.parse import urlencode

from . import LKG_POINTER_TAG, LKG_TAG_PREFIX, MAIN_BRANCH, STAGING_BRANCH
from .clients import ClientError, _Http

IST = timezone(timedelta(hours=5, minutes=30))
PIPELINES = {
    "validation": "WinUI-Staging-Validation",
    "promotion": "WinUI-Staging-Promotion",
    "monitor": "WinUI-Staging-PromotionMonitor",
    "sync": "WinUI-Staging-SyncMain",
    "culprit": "WinUI-Staging-Culprit",
    "probe": "WinUI-Staging-Probe",
    "revert": "WinUI-Staging-Revert",
}
# Validation stage display names -> keys in the run summary.
STAGES = {"build": "Build", "bvt": "BVT", "changeTests": "Change-specific tests", "finish": "Finish"}
PR_COLUMNS = ("waiting-on-review", "waiting-on-author", "merged-in-staging", "in-lkg", "promoted")
SKIP_RUN_MINUTES = 25  # a completed validation run shorter than this was a plan-skip (no build)

FINISH_RE = re.compile(r"run (\d+): (pass|fail)(?: \((\w+)\))?; consecutiveFailures=(\d+) stalled=(\w+)")
INCIDENT_RE = re.compile(r"\b(INC-\d{12}-\d+)\b")
PLAN_RE = re.compile(r"plan: run=(\w+) reason=(.*?)(?: window=(\d+))?(?: selectors=(\d+))?\s*$")
CUT_RE = re.compile(r"promotion cut: (\w+) \((.*)\)")
SLASH_RE = re.compile(r"^\s*(/(?:staging|promotion|lkg|approve-revert|agent-review|eject|reject)\b[^\n]*)", re.M)
_ANSI = re.compile(r"^\S+Z ")


def _dt(text):
    if not text:
        return None
    try:
        return datetime.fromisoformat(str(text).replace("Z", "+00:00"))
    except ValueError:
        return None


def _iso(value):
    return value.astimezone(timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ") if value else ""


# ------------------------------------------------------------------ pure parsing and classification

def classify_pr(pr, in_lkg, in_main):
    """Board column for a staging PR (None for a PR closed without merging)."""
    if pr.get("state") == "MERGED":
        return "promoted" if in_main else "in-lkg" if in_lkg else "merged-in-staging"
    if pr.get("state") != "OPEN":
        return None
    if pr.get("isDraft") or pr.get("reviewDecision") == "CHANGES_REQUESTED" or pr.get("unresolvedThreads", 0) > 0 \
            or pr.get("checks") in ("FAILURE", "ERROR"):
        return "waiting-on-author"
    return "waiting-on-review"


def parse_finish(text):
    """The validation-finish summary: result, failure type, incident, failure streak and stall."""
    out = {}
    lines = [_ANSI.sub("", line) for line in (text or "").splitlines()]
    for line in lines:
        match = FINISH_RE.search(line)
        if match:
            out.update(result=match.group(2), failureType=match.group(3) or "",
                       consecutiveFailures=int(match.group(4)), stalled=match.group(5) == "True")
        incident = INCIDENT_RE.search(line)
        if incident and "incident" not in out:
            out["incident"] = incident.group(1)
    return out


def current_lkg(tags, pointer):
    """The current LKG is the `latest` pointer tag (moved back when the newest LKG is invalidated), shown with the
    newest historical tag at that commit; the newest tag only when there is no pointer. Tags are newest first."""
    if not pointer or not pointer.get("sha"):
        return dict(tags[0]) if tags else None
    match = next((t for t in tags if t["sha"] == pointer["sha"]), None)
    return dict(match) if match else {"tag": LKG_POINTER_TAG, "sha": pointer["sha"], "createdAt": pointer["createdAt"]}


def parse_plan(text):
    for line in (text or "").splitlines():
        match = PLAN_RE.search(_ANSI.sub("", line))
        if match:
            return {"run": match.group(1) == "True", "reason": match.group(2).strip(),
                    "window": int(match.group(3) or 0), "selectors": int(match.group(4) or 0)}
    return {}


def parse_cut(text):
    for line in (text or "").splitlines():
        match = CUT_RE.search(line)
        if match:
            return {"cut": match.group(1) == "True", "reason": match.group(2)}
    if "Reference already exists" in (text or ""):
        return {"cut": False, "reason": "the LKG was already cut (branch exists)"}
    return {}


def _record_status(record):
    if record is None:
        return "-"
    state, result = record.get("state"), record.get("result")
    if state == "completed":
        return {"succeeded": "pass", "succeededWithIssues": "pass", "failed": "fail", "canceled": "cancelled",
                "skipped": "skipped", "abandoned": "cancelled"}.get(result, result or "-")
    return {"inProgress": "running", "pending": "pending"}.get(state, state or "-")


def summarize_run(build, records=None, finish=None):
    """One validation run: per-stage status (Build, BVT, change tests), infra classification and outcome."""
    queued, finished = _dt(build.get("queueTime")), _dt(build.get("finishTime"))
    started = _dt(build.get("startTime")) or queued
    minutes = int(((finished or datetime.now(timezone.utc)) - started).total_seconds() // 60) if started else 0
    stages = {}
    if records is not None:
        by_name = {r.get("name"): r for r in records if r.get("type") == "Stage"}
        stages = {key: _record_status(by_name.get(name)) for key, name in STAGES.items()}
    status = build.get("status")
    finish = dict(finish or {})
    if status != "completed":
        outcome = "running"
    elif build.get("result") == "canceled":
        outcome = "cancelled"
    elif records is None or stages.get("build") in ("skipped", "-"):
        # Plan-only runs: skipped when Plan succeeded (nothing to validate); a failed Plan is a failed run.
        outcome = "skipped" if build.get("result") in ("succeeded", "partiallySucceeded") else "fail"
        if outcome == "fail" and not finish.get("failureType"):
            finish["failureType"] = "plan"
    else:
        outcome = finish.get("result") or ("pass" if build.get("result") == "succeeded" else "fail")
    failure_type = finish.get("failureType", "")
    infra = "-" if outcome in ("running", "skipped") else "fail" if failure_type in ("infra", "plan") else \
        "cancelled" if outcome == "cancelled" else "pass"
    return {
        "id": build.get("id"), "url": (build.get("_links") or {}).get("web", {}).get("href", ""),
        "sha": build.get("sourceVersion", ""), "queuedAt": _iso(queued), "finishedAt": _iso(finished),
        "minutes": minutes, "status": status, "outcome": outcome, "failureType": failure_type,
        "incident": finish.get("incident", ""), "stages": stages, "infra": infra,
        "reason": build.get("reason", ""),
    }


def staging_status(frozen, runs, plan, recorded=None):
    """Overall state: kill-switch > stalled > frozen > failing > running > healthy (runs newest first).

    `recorded` is the controller's stored PipelineState; it decides kill switch, stall and freeze when available. A
    posted slash command is only a request until the Promotion Monitor applies it, so comments never change the state.
    Without the store, the stall is inferred from the newest run (Plan's skip reason or Finish's stalled flag)."""
    validated = [r for r in runs if r["outcome"] not in ("skipped", "running", "cancelled")]
    if recorded is not None:
        if recorded.get("killSwitch"):
            return "kill-switch"
        stalled, frozen = bool(recorded.get("stalled")), bool(recorded.get("frozen"))
    else:
        stalled = "stalled" in (plan or {}).get("reason", "") or bool(validated and validated[0].get("stalled"))
        if (plan or {}).get("run") or (runs and runs[0]["outcome"] == "running"):
            stalled = False  # the newest run's Plan went ahead, so the pipeline is no longer stalled
    if stalled:
        return "stalled"
    if frozen:
        return "frozen"
    if validated and validated[0]["outcome"] == "fail":
        return "failing"
    if runs and runs[0]["outcome"] == "running":
        return "running"
    return "healthy"


def _claim_state(claim):
    """`applied` only for a completed action: a queued command follows its request (`claim["request"]`) until the
    Promotion Monitor records done, failed or skipped."""
    result = claim.get("result")
    if result == "queued":
        status = str((claim.get("request") or {}).get("status", ""))
        if not status:
            return "unconfirmed"
        if status == "pending":
            return "queued"
        if status == "done":
            return "applied"
        return "failed" if status.startswith("failed") else "skipped"
    return {"ok": "applied", "denied": "denied", "error": "error"}.get(result, "unconfirmed")


def request_states(overrides, outcomes, now=None, grace=timedelta(minutes=30)):
    """Marks each posted slash command from the outcome the Promotion Monitor records on that exact comment's claim
    (`outcomes`: comment id -> claim, None when there is no store). Applied or denied only from an exact match;
    a claim without an outcome (handled before outcomes were recorded) stays unconfirmed, and a comment the monitor
    has not claimed is pending for `grace`, then not handled."""
    from .commands import parse_command

    out = []
    for o in overrides:
        state = "unconfirmed"
        if outcomes is not None:
            claim = outcomes.get(str(o.get("id")))
            if parse_command(o["command"]) is None:
                state = "not a command"
            elif claim:
                state = _claim_state(claim)
            else:
                posted = _dt(o["at"])
                state = "pending" if now is None or posted is None or now - posted < grace else "not handled"
        out.append(dict(o, state=state))
    return out


def trend(runs, now, days=30):
    """Per IST day: validated runs by outcome, plan-skips, and the day's last validated outcome."""
    start = (now.astimezone(IST) - timedelta(days=days - 1)).date()
    out = {}
    for offset in range(days):
        day = (start + timedelta(days=offset)).isoformat()
        out[day] = {"date": day, "pass": 0, "test": 0, "build": 0, "infra": 0, "cancelled": 0, "skipped": 0,
                    "last": ""}
    for run in sorted(runs, key=lambda r: r["queuedAt"]):
        when = _dt(run["queuedAt"])
        day = when.astimezone(IST).date().isoformat() if when else ""
        if day not in out:
            continue
        bucket = out[day]
        if run["outcome"] == "pass":
            bucket["pass"] += 1
        elif run["outcome"] == "fail":
            kind = {"test": "test", "build": "build", "infra": "infra", "plan": "infra"}.get(run["failureType"], "test")
            bucket[kind] += 1
        elif run["outcome"] in ("cancelled", "skipped"):
            bucket[run["outcome"]] += 1
        if run["outcome"] in ("pass", "fail"):
            bucket["last"] = run["outcome"]
    return list(out.values())


def slash_commands(comments):
    """Operator overrides posted on the tracking issue, newest first."""
    out = []
    for comment in comments:
        for match in SLASH_RE.finditer(comment.get("body") or ""):
            out.append({"id": comment.get("id"), "at": comment.get("created_at", ""),
                        "actor": (comment.get("user") or {}).get("login", ""),
                        "command": match.group(1).strip()[:200], "url": comment.get("html_url", "")})
    return sorted(out, key=lambda c: c["at"], reverse=True)


def pool_summary(name, agents):
    """Agent counts for a pool. Elastic (1ES hosted) pools keep deprovisioned agents as offline."""
    enabled = [a for a in agents if a.get("enabled", True)]
    online = [a for a in enabled if a.get("status") == "online"]
    busy = sum(1 for a in online if a.get("assignedRequest") is not None)
    return {"name": name, "total": len(agents), "online": len(online), "busy": busy, "idle": len(online) - busy,
            "offline": len(agents) - len(online), "utilization": round(100 * busy / len(online)) if online else 0}


# ------------------------------------------------------------------ I/O

class LiveCollector:
    """Reads GitHub, Azure DevOps and the local git clone. Tokens come from callables so they can be refreshed."""

    def __init__(self, repo, ado_url, github_token, ado_token, git_dir, tracking_issue=None, days=30, opener=None,
                 store=None):
        self.repo, self.git_dir, self.issue, self.days, self.store = repo, git_dir, tracking_issue, days, store
        self.ado_url = ado_url.rstrip("/")
        self.ado_org_url = self.ado_url.rsplit("/", 1)[0]
        self.github_token, self.ado_token, self.opener = github_token, ado_token, opener
        self.definitions = {}
        self.cache = {}  # completed-run facts: timelines, parsed logs, pool ids

    # --- clients
    def _gh(self):
        return _Http({"Authorization": f"Bearer {self.github_token()}", "Accept": "application/vnd.github+json",
                      "X-GitHub-Api-Version": "2022-11-28"}, self.opener)

    def _ado(self):
        return _Http({"Authorization": f"Bearer {self.ado_token()}", "Accept": "application/json"}, self.opener)

    def gh_graphql(self, query, variables):
        result = self._gh().request("POST", "https://api.github.com/graphql", {"query": query, "variables": variables})
        if result.get("errors"):
            raise ClientError(200, json.dumps(result["errors"])[:500])
        return result["data"]

    def ado_get(self, path, org_level=False):
        base = self.ado_org_url if org_level else self.ado_url
        return self._ado().request("GET", f"{base}/_apis/{path}")

    def git(self, *args):
        """git output; raises on a nonzero exit so the caller reports the source error instead of using bad data."""
        result = subprocess.run(["git", *args], cwd=self.git_dir, capture_output=True, text=True, encoding="utf-8",
                                errors="replace")
        if result.returncode != 0:
            raise RuntimeError(f"git {args[0]} exited {result.returncode}: {result.stderr.strip()[:300]}")
        return result.stdout.strip()

    # --- Azure DevOps
    def definition(self, key):
        if key not in self.definitions:
            found = (self.ado_get(f"build/definitions?{urlencode({'name': PIPELINES[key]})}&api-version=7.1") or {})
            values = found.get("value", [])
            self.definitions[key] = values[0]["id"] if values else None
        return self.definitions[key]

    def builds(self, key, since=None, top=50):
        definition = self.definition(key)
        if not definition:
            return []
        query = {"definitions": definition, "$top": top, "queryOrder": "queueTimeDescending"}
        if since:
            query["minTime"] = _iso(since)
        return (self.ado_get(f"build/builds?{urlencode(query)}&api-version=7.1") or {}).get("value", [])

    def timeline(self, build):
        key = ("timeline", build["id"])
        if key in self.cache:
            return self.cache[key]
        records = (self.ado_get(f"build/builds/{build['id']}/timeline?api-version=7.1") or {}).get("records", [])
        if build.get("status") == "completed":
            self.cache[key] = records
        return records

    def task_log(self, build, records, task_name):
        key = ("log", build["id"], task_name)
        if key in self.cache:
            return self.cache[key]
        record = next((r for r in records if r.get("type") == "Task" and task_name in (r.get("name") or "")
                       and r.get("log")), None)
        text = ""
        if record:
            try:
                text = self._ado().request("GET", record["log"]["url"]) or ""
            except ClientError:
                text = ""
        if isinstance(text, dict):  # the logs API answers JSON lines when asked for JSON
            text = "\n".join(str(line) for line in text.get("value", []))
        if build.get("status") == "completed" and record and record.get("state") == "completed":
            self.cache[key] = text
        return text if isinstance(text, str) else ""

    def validation_runs(self, now):
        runs, latest_plan = [], {}
        for index, build in enumerate(self.builds("validation", now - timedelta(days=self.days), top=1000)):
            started, finished = _dt(build.get("startTime")), _dt(build.get("finishTime"))
            short = started and finished and (finished - started) < timedelta(minutes=SKIP_RUN_MINUTES) \
                and build.get("result") == "succeeded"
            if short and index > 0:
                runs.append(summarize_run(build))
                continue
            records = self.timeline(build)
            finish = {}
            if build.get("status") == "completed" and build.get("result") != "succeeded":
                finish = parse_finish(self.task_log(build, records, "validation-finish"))
            summary = summarize_run(build, records, finish)
            summary["stalled"] = finish.get("stalled", False)
            summary["consecutiveFailures"] = finish.get("consecutiveFailures")
            if index == 0:
                latest_plan = parse_plan(self.task_log(build, records, "validation-plan"))
                summary["plan"] = latest_plan
            runs.append(summary)
        return runs, latest_plan

    def promotion_cuts(self, now):
        cuts = []
        for build in self.builds("promotion", now - timedelta(days=self.days), top=40):
            cut = {}
            if build.get("status") == "completed":
                cut = parse_cut(self.task_log(build, self.timeline(build), "promotion-cut"))
            cuts.append({"id": build["id"], "url": (build.get("_links") or {}).get("web", {}).get("href", ""),
                         "queuedAt": build.get("queueTime", ""), "status": build.get("status"),
                         "result": build.get("result", ""), **cut})
        return cuts

    def recovery_runs(self, now):
        out = []
        for key in ("culprit", "probe", "revert", "sync"):
            for build in self.builds(key, now - timedelta(days=self.days), top=15):
                params = build.get("templateParameters") or {}
                out.append({"pipeline": key, "id": build["id"], "queuedAt": build.get("queueTime", ""),
                            "status": build.get("status"), "result": build.get("result", ""),
                            "incident": params.get("incidentId", ""), "sha": params.get("sha", ""),
                            "url": (build.get("_links") or {}).get("web", {}).get("href", "")})
        return sorted(out, key=lambda r: r["queuedAt"], reverse=True)

    def pools(self, records):
        queue_ids = sorted({r.get("queueId") for r in records if r.get("type") == "Job" and r.get("queueId")})
        out = []
        for queue_id in queue_ids:
            key = ("pool", queue_id)
            if key not in self.cache:
                queue = self.ado_get(f"distributedtask/queues/{queue_id}?api-version=7.1-preview.1") or {}
                self.cache[key] = (queue.get("pool") or {})
            pool = self.cache[key]
            if not pool.get("id"):
                continue
            agents = (self.ado_get(f"distributedtask/pools/{pool['id']}/agents?includeAssignedRequest=true"
                                   f"&api-version=7.1", org_level=True) or {}).get("value", [])
            jobs = [r for r in records if r.get("type") == "Job" and r.get("queueId") == queue_id]
            summary = pool_summary(pool.get("name", str(queue_id)), agents)
            summary["hosted"] = bool(pool.get("isHosted"))
            summary["stagingJobs"] = {"running": sum(1 for j in jobs if j.get("state") == "inProgress"),
                                      "waiting": sum(1 for j in jobs if j.get("state") == "pending")}
            out.append(summary)
        return out

    # --- GitHub
    PR_QUERY = """
    query($q: String!) { search(query: $q, type: ISSUE, first: 100) { nodes { ... on PullRequest {
      number title url state isDraft createdAt updatedAt mergedAt reviewDecision baseRefName
      author { login } labels(first: 10) { nodes { name } } mergeCommit { oid }
      reviewThreads(first: 50) { nodes { isResolved } }
      commits(last: 1) { nodes { commit { statusCheckRollup { state } } } } } } } }"""

    def pull_requests(self, query):
        nodes = self.gh_graphql(self.PR_QUERY, {"q": query})["search"]["nodes"]
        out = []
        for n in nodes:
            if not n:
                continue
            rollup = ((n.get("commits") or {}).get("nodes") or [{}])[0].get("commit", {}).get("statusCheckRollup")
            out.append({"number": n["number"], "title": n["title"], "url": n["url"], "state": n["state"],
                        "isDraft": n["isDraft"], "createdAt": n["createdAt"], "updatedAt": n["updatedAt"],
                        "mergedAt": n.get("mergedAt"), "reviewDecision": n.get("reviewDecision"),
                        "author": (n.get("author") or {}).get("login", ""),
                        "labels": [l["name"] for l in (n.get("labels") or {}).get("nodes", [])],
                        "mergeCommit": (n.get("mergeCommit") or {}).get("oid", ""),
                        "unresolvedThreads": sum(1 for t in (n.get("reviewThreads") or {}).get("nodes", [])
                                                 if not t.get("isResolved")),
                        "checks": (rollup or {}).get("state", "")})
        return out

    def frozen(self):
        """True or False from the STAGING_FROZEN Actions variable; raises when it cannot be read (shown as unknown)."""
        variable = self._gh().request("GET", f"https://api.github.com/repos/{self.repo}/actions/variables/"
                                             f"STAGING_FROZEN")
        return str((variable or {}).get("value", "")).lower() == "true"

    def tracking_comments(self):
        if not self.issue:
            return []
        try:
            return self._gh().request("GET", f"https://api.github.com/repos/{self.repo}/issues/{self.issue}/comments"
                                             f"?per_page=100&sort=created&direction=desc") or []
        except ClientError as error:
            # Status only: the response body can echo request details and must not reach the dashboard.
            raise RuntimeError(f"GitHub returned {error.status} reading tracking issue #{self.issue} comments") \
                from None

    # --- state store (the controller's recorded state; only the pipeline identity can read it)
    def recorded_state(self):
        stored = self.store.get("state", "pipeline")
        return stored.value if stored else {}

    def comment_outcomes(self, ids):
        """The monitor's claim (with the command's outcome) for each comment id it handled."""
        out = {}
        for cid in {str(i) for i in ids if i is not None}:
            stored = self.store.get("comments", cid)
            if stored:
                claim = dict(stored.value)
                if claim.get("requestKey"):
                    request = self.store.get("requests", claim["requestKey"])
                    claim["request"] = request.value if request else None
                out[cid] = claim
        return out

    # --- git
    def lkg(self, warnings=None):
        try:
            self.git("fetch", "--quiet", "--no-tags", "origin", MAIN_BRANCH, STAGING_BRANCH,
                     f"+refs/tags/{LKG_TAG_PREFIX}*:refs/tags/{LKG_TAG_PREFIX}*")
        except RuntimeError as error:  # keep going from the local refs, but say they may be stale
            if warnings is not None:
                warnings.append(f"git fetch failed, LKG and PR columns may be stale: {error}")
        rows = self.git("for-each-ref", f"refs/tags/{LKG_TAG_PREFIX}", "--sort=-creatordate",
                        "--format=%(refname:short)|%(*objectname)%(objectname)|%(creatordate:iso-strict)").splitlines()
        tags, pointer = [], None
        for row in rows:
            name, sha, created = (row.split("|") + ["", ""])[:3]
            if name == LKG_POINTER_TAG:
                pointer = {"sha": sha[:40], "createdAt": created}
            else:
                tags.append({"tag": name, "sha": sha[:40], "createdAt": created})
        head = self.git("rev-parse", f"origin/{STAGING_BRANCH}")
        latest = current_lkg(tags, pointer)
        if latest:
            latest["commitsSince"] = int(self.git("rev-list", "--count", "--first-parent",
                                                  f"{latest['sha']}..origin/{STAGING_BRANCH}") or 0)
        return {"head": head, "latest": latest, "history": tags[:30]}

    def ancestry(self, ref, since_days=120):
        return set(self.git("rev-list", f"--since={since_days}.days", ref).split())

    # --- snapshot
    def collect(self, now=None):
        now = now or datetime.now(timezone.utc)
        errors = []

        def guard(name, fn, default):
            try:
                return fn()
            except Exception as error:  # a failing source must not blank the whole dashboard
                errors.append(f"{name}: {str(error)[:300]}")
                return default

        lkg = guard("git", lambda: self.lkg(errors), {"head": "", "latest": None, "history": []})
        runs, plan = guard("validation runs", lambda: self.validation_runs(now), ([], {}))
        in_lkg = guard("git ancestry (part of LKG)",
                       lambda: self.ancestry(lkg["latest"]["sha"]) if lkg.get("latest") else set(), set())
        in_main = guard("git ancestry (promoted to main)", lambda: self.ancestry(f"origin/{MAIN_BRANCH}"), set())
        since = (now - timedelta(days=self.days)).date().isoformat()
        prs = guard("pull requests", lambda: self.pull_requests(
            f"repo:{self.repo} is:pr base:{STAGING_BRANCH} updated:>={since}"), [])
        board = {column: [] for column in PR_COLUMNS}
        for pr in prs:
            column = classify_pr(pr, pr["mergeCommit"] in in_lkg, pr["mergeCommit"] in in_main)
            if column:
                board[column].append(pr)
        promotions = guard("promotion PRs", lambda: self.pull_requests(
            f"repo:{self.repo} is:pr base:{MAIN_BRANCH} label:promotion"), [])
        recorded = guard("state store", self.recorded_state, None) if self.store is not None else None
        frozen = bool(recorded.get("frozen")) if recorded is not None else guard("frozen flag", self.frozen, None)
        comments = guard("tracking issue", self.tracking_comments, None)
        posted = slash_commands(comments or [])
        outcomes = guard("command outcomes", lambda: self.comment_outcomes(o["id"] for o in posted), None) \
            if self.store is not None else None
        overrides = request_states(posted, outcomes, now)
        latest_records = guard("timeline", lambda: next(
            (self.timeline({"id": r["id"], "status": r["status"]}) for r in runs if r["outcome"] != "skipped"), []),
            [])
        return {
            "generatedAt": _iso(now), "source": "live", "repo": self.repo, "stagingBranch": STAGING_BRANCH,
            "status": staging_status(frozen, runs, plan, recorded), "frozen": frozen, "plan": plan,
            "recorded": recorded,
            "lkg": lkg, "runs": [r for r in runs if r["outcome"] != "skipped"][:25],
            "skippedRuns": sum(1 for r in runs if r["outcome"] == "skipped"),
            "trend": trend(runs, now, self.days), "prBoard": board,
            "reverts": [p for p in prs if "revert" in p["labels"]],
            "promotions": promotions, "promotionCuts": guard("promotion runs", lambda: self.promotion_cuts(now), []),
            "recovery": guard("recovery runs", lambda: self.recovery_runs(now), []),
            "overrides": overrides, "overridesUnavailable": comments is None,
            "pools": guard("pools", lambda: self.pools(latest_records), []),
            "trackingIssue": self.issue, "errors": errors,
        }
