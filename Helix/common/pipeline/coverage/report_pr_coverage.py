# Copyright (c) Microsoft Corporation.
# Licensed under the MIT License.
"""Trusted, scheduled reporter. Never checks out or executes candidate code."""

import datetime as dt
import hashlib
import io
import json
import os
from pathlib import Path
import re
import subprocess
import urllib.error
import urllib.parse
import urllib.request
import zipfile
from xml.etree.ElementTree import ParseError

from pr_coverage import (Unavailable, apply_change_scope, compare, parse_diff,
                         plan_changes, read_lines, render, validate_snapshot)


ADO = "https://dev.azure.com/microsoft/"
PROJECT = "f05f4dbf-3077-427d-91e0-b66d9e4ca374"
GITHUB = "https://api.github.com/repos/microsoft/microsoft-ui-xaml/"
MARKER = "<!-- winui-pr-coverage:"
CHECK = "WinUI PR coverage"
MAX_BYTES = 128 * 1024 * 1024


class Api:
    def __init__(self, base, token):
        self.base, self.token = base, token

    def request(self, path, method="GET", body=None, raw=False):
        url = urllib.parse.urljoin(self.base, path)
        if not url.startswith(self.base):
            raise ValueError("API request escaped its configured origin/scope.")
        data = None if body is None else json.dumps(body).encode()
        request = urllib.request.Request(
            url, method=method, data=data,
            headers={"Accept": "application/json", "Content-Type": "application/json",
                     "User-Agent": "WinUI-PRCoverage", "X-GitHub-Api-Version": "2022-11-28"})
        # Do not forward service credentials to the signed blob URL on an artifact redirect.
        request.add_unredirected_header("Authorization", "Bearer " + self.token)
        with urllib.request.urlopen(request, timeout=120) as response:
            value = response.read(MAX_BYTES + 1)
            if len(value) > MAX_BYTES:
                raise Unavailable("Coverage API response exceeds the size limit.")
            return (value if raw else json.loads(value)), response.headers

    def get(self, path):
        return self.request(path)[0]

    def values(self, path):
        token = None
        while True:
            suffix = "&continuationToken=" + urllib.parse.quote(token, safe="") if token else ""
            page, headers = self.request(path + suffix)
            yield from page["value"]
            token = headers.get("x-ms-continuationtoken")
            if not token:
                break

    def github_pages(self, path):
        page = 1
        while True:
            result = self.get(path + ("&" if "?" in path else "?") + f"per_page=100&page={page}")
            yield from result
            if len(result) < 100:
                break
            page += 1


def build_path(suffix):
    return f"{PROJECT}/_apis/build/{suffix}"


def load_snapshot(ado, build):
    artifacts = ado.get(build_path(f"builds/{build['id']}/artifacts?api-version=7.1"))["value"]
    artifacts = [a for a in artifacts if re.fullmatch(r"PRCoverage_\d+", a["name"])]
    if not artifacts:
        raise Unavailable("Build has no PR coverage snapshot artifact.")
    artifact = max(artifacts, key=lambda a: int(a["name"].rsplit("_", 1)[1]))
    data = ado.request(artifact["resource"]["downloadUrl"], raw=True)[0]
    with zipfile.ZipFile(io.BytesIO(data)) as archive:
        entries = archive.infolist()
        if len(entries) > 16 or len({e.filename for e in entries}) != len(entries):
            raise Unavailable("Snapshot has too many entries or duplicate paths.")
        if sum(e.file_size for e in entries) > MAX_BYTES:
            raise Unavailable("Expanded snapshot exceeds the size limit.")
        names = [e.filename for e in entries if e.filename.endswith("/snapshot.json") or e.filename == "snapshot.json"]
        if len(names) != 1:
            raise Unavailable("Snapshot artifact must contain exactly one manifest.")
        prefix = names[0][:-len("snapshot.json")]
        snapshot = json.loads(archive.read(names[0]).decode("utf-8-sig"))
        timeline = ado.get(build_path(f"builds/{build['id']}/timeline?api-version=7.1"))
        runs = list(ado.values(f"{PROJECT}/_apis/test/runs?buildUri="
                              + urllib.parse.quote(build["uri"], safe="") + "&api-version=7.1"))
        versions = validate_snapshot(snapshot, build, timeline, runs)
        lines = {}
        for module in snapshot["configuration"]["modules"]:
            filename = f"{prefix}{module}/corrected.cobertura.xml"
            if filename not in archive.namelist():
                raise Unavailable(f"No corrected coverage for {module}.")
            lines[module] = read_lines(archive.read(filename), snapshot["sourceRoot"])
    return snapshot, versions, lines


def git(*args):
    return subprocess.check_output(
        ["git", "-c", "core.hooksPath=NUL", "-c", "core.quotePath=false", *args],
        text=True, encoding="utf-8", stderr=subprocess.PIPE, timeout=300)


def diff_for(base, candidate):
    for sha in (base, candidate):
        if not re.fullmatch("[0-9a-f]{40}", sha):
            raise Unavailable("Invalid source revision.")
        git("fetch", "--quiet", "--depth=1", "--no-tags", "--no-recurse-submodules",
            "https://github.com/microsoft/microsoft-ui-xaml.git", sha)
    header = git("cat-file", "-p", candidate).split("\n\n", 1)[0]
    parents = [line.split()[1] for line in header.splitlines() if line.startswith("parent ")]
    if len(parents) != 2 or parents[0] != base:
        raise Unavailable("Candidate is not a PR merge based on the exact baseline revision.")
    patch = git("diff", "--no-ext-diff", "--no-textconv", "--find-renames",
                "--unified=0", base, candidate, "--")
    return parse_diff(patch), parents[1]


def decision(ado, build, baseline_build, pull, tolerance):
    if baseline_build is None:
        raise Unavailable("No successful coverage baseline exists for this exact target commit. "
                          "Run the producer on the target branch/revision; no cached ancestor is substituted.")
    try:
        old, old_versions, old_lines = load_snapshot(ado, baseline_build)
        new, new_versions, new_lines = load_snapshot(ado, build)
    except urllib.error.HTTPError as error:
        if error.code not in (404, 410):
            raise
        raise Unavailable("A required snapshot artifact or test record has expired/is missing.") from error
    except Unavailable:
        raise
    except (KeyError, TypeError, ValueError, UnicodeDecodeError, zipfile.BadZipFile, ParseError) as error:
        raise Unavailable(f"Malformed coverage snapshot: {error}") from error
    if old["configuration"] != new["configuration"] or old_versions != new_versions:
        raise Unavailable("Baseline and PR have different collection policy, test configuration, OS or tool version.")
    if old["commit"] != pull["base"]["sha"] or new["parents"] != [pull["base"]["sha"], pull["head"]["sha"]]:
        raise Unavailable("Baseline or candidate no longer matches the current PR base/head.")
    changes, head = diff_for(old["commit"], new["commit"])
    if head != pull["head"]["sha"]:
        raise Unavailable("Candidate merge has an unexpected head parent.")
    result = compare(old_lines, new_lines, changes, tolerance)
    apply_change_scope(result, plan_changes(changes), old_lines, new_lines)
    result["baselineBuildId"] = baseline_build["id"]
    return result


def current_pull(gh, number, build, base, head):
    pull = gh.get(f"pulls/{number}")
    return (pull["state"] == "open" and pull["head"]["sha"] == head
            and pull["base"]["sha"] == base
            and pull.get("merge_commit_sha") == build["sourceVersion"])


def already_reported(gh, number, build, pull):
    provenance = (f"Baseline `{pull['base']['sha']}`; candidate `{build['sourceVersion']}`; "
                  f"PR head `{pull['head']['sha']}`.")
    for comment in gh.github_pages(f"issues/{number}/comments"):
        if (comment["user"]["login"] == os.environ["COVERAGE_REPORTER_LOGIN"]
                and comment["body"].startswith(f"{MARKER}{build['id']}:")
                and provenance in comment["body"]
                and any(f"## WinUI PR coverage: {status}\n" in comment["body"]
                        for status in ("regressed", "no-regression"))):
            return True
    return False


def report(gh, number, build, pull, result, summary):
    """Idempotent reporting; callers serialize runs with the protected resource lock."""
    head, base = pull["head"]["sha"], pull["base"]["sha"]
    digest = hashlib.sha256(summary.encode()).hexdigest()
    comments = list(gh.github_pages(f"issues/{number}/comments"))
    own_login = os.environ["COVERAGE_REPORTER_LOGIN"]
    own = [c for c in comments if c["user"]["login"] == own_login and c["body"].startswith(MARKER)]
    if len(own) > 1:
        raise Unavailable("Multiple reporter comments exist; reconcile them before publishing.")
    existing = own[0] if own else None
    if existing:
        match = re.match(r"<!-- winui-pr-coverage:(\d+):([0-9a-f]+) -->", existing["body"])
        if not match:
            raise Unavailable("Reporter comment has invalid revision metadata.")
        if int(match[1]) > build["id"] or (int(match[1]) == build["id"] and match[2] == digest):
            return
    if not current_pull(gh, number, build, base, head):
        print(f"Skipping superseded PR {number}, build {build['id']}.")
        return
    checks, page = [], 1
    while True:
        batch = gh.get(f"commits/{head}/check-runs?check_name=" + urllib.parse.quote(CHECK)
                       + f"&filter=all&per_page=100&page={page}")["check_runs"]
        checks.extend(batch)
        if len(batch) < 100:
            break
        page += 1
    existing_check = next((c for c in checks if c["external_id"] == str(build["id"])
                           and (own_login != "github-actions[bot]"
                                or c.get("app", {}).get("slug") == "github-actions")), None)
    check = {
        "name": CHECK, "head_sha": head, "external_id": str(build["id"]),
        "status": "completed", "conclusion": "neutral",
        "details_url": build["_links"]["web"]["href"],
        "output": {"title": "Coverage " + result["status"] + " (warning-only)", "summary": summary},
    }
    if existing_check:
        check.pop("head_sha")
        gh.request(f"check-runs/{existing_check['id']}", "PATCH", check)
    else:
        gh.request("check-runs", "POST", check)
    # Recheck after the first network write. A subsequent commit gets its own check run;
    # the stable comment must never be knowingly rewritten for an obsolete revision.
    if not current_pull(gh, number, build, base, head):
        return
    body = f"{MARKER}{build['id']}:{digest} -->\n" + summary
    if existing:
        gh.request(f"issues/comments/{existing['id']}", "PATCH", {"body": body})
    else:
        gh.request(f"issues/{number}/comments", "POST", {"body": body})


def scan(ado, gh, definition, tolerance, out, report_url):
    """Compare Azure snapshots; the trusted caller supplies reporting identity and credentials."""
    if type(definition) is not int or definition <= 0:
        raise ValueError("Configure a positive coverage producer definition ID.")
    # Validate even when there are no eligible PRs.
    compare({}, {}, [], tolerance)
    if not os.environ["COVERAGE_REPORTER_LOGIN"]:
        raise RuntimeError("The protected reporting identity must be configured.")
    cutoff = dt.datetime.now(dt.timezone.utc) - dt.timedelta(days=7)
    builds = list(ado.values(build_path(
        f"builds?definitions={definition}&minTime={urllib.parse.quote(cutoff.isoformat())}"
        "&statusFilter=completed&queryOrder=finishTimeDescending&$top=100&api-version=7.1")))
    latest = {}
    for build in builds:
        match = re.fullmatch(r"refs/pull/(\d+)/merge", build["sourceBranch"])
        if build.get("reason") == "pullRequest" and match:
            number = int(match[1])
            if number not in latest or build["id"] > latest[number]["id"]:
                latest[number] = build
    out = Path(out)
    out.mkdir(parents=True, exist_ok=True)
    for number, item in latest.items():
        build = ado.get(build_path(f"builds/{item['id']}?api-version=7.1"))
        if build["repository"]["name"].lower() != "microsoft/microsoft-ui-xaml":
            raise Unavailable("Producer build belongs to another repository.")
        pull = gh.get(f"pulls/{number}")
        if not current_pull(gh, number, build, pull["base"]["sha"], pull["head"]["sha"]):
            continue
        if already_reported(gh, number, build, pull):
            continue
        baseline_path = build_path(
            f"builds?definitions={definition}&branchName="
            + urllib.parse.quote("refs/heads/" + pull["base"]["ref"], safe="")
            + "&statusFilter=completed&resultFilter=succeeded&queryOrder=finishTimeDescending"
              "&$top=100&api-version=7.1")
        baseline = next((b for b in ado.values(baseline_path)
                         if b["sourceVersion"] == pull["base"]["sha"]), None)
        if baseline:
            baseline = ado.get(build_path(f"builds/{baseline['id']}?api-version=7.1"))
        try:
            result = decision(ado, build, baseline, pull, tolerance)
        except Unavailable as error:
            result = {"status": "unavailable", "reason": str(error)}
        result.update(
            baseSha=pull["base"]["sha"], candidateSha=build["sourceVersion"],
            headSha=pull["head"]["sha"], buildId=build["id"],
            reportUrl=report_url,
            baselineUrl=baseline["_links"]["web"]["href"] if baseline else None)
        url = build["_links"]["web"]["href"]
        summary = render(result, pull["base"]["sha"], build["sourceVersion"], pull["head"]["sha"], url)
        (out / f"pr-{number}.json").write_text(json.dumps(result, indent=2), encoding="utf-8")
        (out / f"pr-{number}.md").write_text(summary, encoding="utf-8")
        report(gh, number, build, pull, result, summary)
        print(f"PR {number}, build {build['id']}: {result['status']}")


def run():
    if os.environ.get("BUILD_SOURCEBRANCH") != "refs/heads/main" or os.environ.get("BUILD_REASON") == "PullRequest":
        raise RuntimeError("The reporter must run from trusted main, never PR YAML.")
    ado = Api(ADO, os.environ["SYSTEM_ACCESSTOKEN"])
    reporter_build = ado.get(build_path(f"builds/{os.environ['BUILD_BUILDID']}?api-version=7.1"))
    scan(ado, Api(GITHUB, os.environ["GITHUB_TOKEN"]),
         int(os.environ["COVERAGE_DEFINITION_ID"]), float(os.environ["COVERAGE_TOLERANCE_PP"]),
         os.environ["COVERAGE_REPORT_DIR"], reporter_build["_links"]["web"]["href"] + "&view=artifacts")


if __name__ == "__main__":
    run()
