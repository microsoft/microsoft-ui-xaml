"""Command-line entry point used by the staging pipelines and workflows.

    python -m agentstaging <command> [options]

Every state-changing command accepts --store (or AGENT_STAGING_STORE) and --dry-run. In dry-run
mode actions are printed instead of executed and the store is a throwaway FileStore copy.
"""

import argparse
from datetime import datetime, timezone
import json
import os
from pathlib import Path
import re
import subprocess
import sys

from . import STAGING_BRANCH, MAIN_BRANCH, LKG_POINTER_TAG
from . import config
from .merge_queue import SYNC_BRANCH_PREFIX
from .models import (PRODUCT_FAILURES, LegResult, PipelineState, StagingCommit, TestFailure, ValidationRun,
                     RESULT_FAIL, RESULT_PASS, parse_iso, utc_iso)
from .store import FileStore, open_store

STATE_TABLE, STATE_KEY = "state", "pipeline"
PR_SUBJECT_RE = re.compile(r"\(#(\d+)\)\s*$")
DEPENDS_RE = re.compile(r"^Depends-On:\s*(.+)$", re.IGNORECASE | re.MULTILINE)
TESTS_RE = re.compile(r"^Tests:\s*(.+)$", re.IGNORECASE | re.MULTILINE)
OWNER_RE = re.compile(r"^PR-Owner:\s*@?(\S+)$", re.IGNORECASE | re.MULTILINE)
AGENT_RE = re.compile(r"^Agent:\s*(.+)$", re.IGNORECASE | re.MULTILINE)
MODEL_RE = re.compile(r"^Model:\s*(.+)$", re.IGNORECASE | re.MULTILINE)


def now_utc():
    return datetime.now(timezone.utc)


DEFAULT_GIT_NAME = "winui-agent-staging"
DEFAULT_GIT_EMAIL = "winui-agent-staging@users.noreply.github.com"


def _pipeline_value(name):
    """Env value, ignoring an unexpanded ADO macro such as `$(STAGING_GIT_NAME)` when the variable is not defined."""
    value = os.environ.get(name, "").strip()
    return "" if value.startswith("$(") else value


def _git_env():
    """Env for git: build agents have no git identity, so merge/revert commits need one (STAGING_GIT_NAME/EMAIL)."""
    env = dict(os.environ)
    name = _pipeline_value("STAGING_GIT_NAME") or DEFAULT_GIT_NAME
    email = _pipeline_value("STAGING_GIT_EMAIL") or DEFAULT_GIT_EMAIL
    for role in ("AUTHOR", "COMMITTER"):
        if not env.get(f"GIT_{role}_NAME"):
            env[f"GIT_{role}_NAME"] = name
        if not env.get(f"GIT_{role}_EMAIL"):
            env[f"GIT_{role}_EMAIL"] = email
    return env


def _git_dir():
    return os.environ.get("AGENT_STAGING_GIT_DIR") or config.REPO_ROOT


def _git(*args, cwd=None):
    # Explicit UTF-8: with the Windows console code page a non-ASCII commit message fails to decode and stdout is None.
    return subprocess.run(["git", *args], cwd=cwd or _git_dir(), check=True, env=_git_env(),
                          capture_output=True, text=True, encoding="utf-8", errors="replace").stdout


def _write_json(path, value):
    Path(path).parent.mkdir(parents=True, exist_ok=True)
    Path(path).write_text(json.dumps(value, indent=2, sort_keys=True), encoding="utf-8")


def _read_json(path):
    # utf-8-sig: files written by Windows PowerShell (Set-Content -Encoding UTF8) start with a BOM.
    return json.loads(Path(path).read_text(encoding="utf-8-sig"))


def _summary(text):
    """Write to the GitHub step summary when present; always echo to stdout."""
    print(text)
    target = os.environ.get("GITHUB_STEP_SUMMARY")
    if target:
        with open(target, "a", encoding="utf-8") as handle:
            handle.write(text + "\n")


def load_state(store) -> PipelineState:
    stored = store.get(STATE_TABLE, STATE_KEY)
    return PipelineState.from_dict(stored.value) if stored else PipelineState()


def save_state(store, state: PipelineState, base: PipelineState):
    """Write the fields `state` changed from `base` (the state it was derived from) over the current row, so a command
    accepted since `base` was read (kill switch, pause, interval) is kept."""
    before = base.to_dict()
    changes = {k: v for k, v in state.to_dict().items() if before.get(k) != v}
    store.update(STATE_TABLE, STATE_KEY, lambda v: dict(v, **changes), default=PipelineState().to_dict())


# ---------------------------------------------------------------- git window


def parse_commit(sha: str, cwd=None) -> StagingCommit:
    raw = _git("show", "-s", "--format=%H%x00%P%x00%an%x00%cI%x00%s%x00%b", sha, cwd=cwd)
    full, parents, author, when, subject, body = (raw.split("\x00") + [""] * 6)[:6]
    files = [f for f in _git("diff-tree", "--no-commit-id", "--name-only", "-r", "-m", "--first-parent", full,
                             cwd=cwd).splitlines() if f]
    pr_match = PR_SUBJECT_RE.search(subject)
    depends = []
    for match in DEPENDS_RE.finditer(body):
        depends += [int(n) for n in re.findall(r"#(\d+)", match.group(1))]
    tests = []
    for match in TESTS_RE.finditer(body):
        tests += [t.strip() for t in match.group(1).split(",") if t.strip()]
    owner = OWNER_RE.search(body)
    agent = AGENT_RE.search(body)
    model = MODEL_RE.search(body)
    kind = "agent"
    resolved = []
    if len(parents.split()) > 1:
        kind = "sync"
        # Files taken unchanged from main were validated by main's PR pipeline; files whose merged content differs
        # from main's tree are staging's own (conflict resolutions or combined edits) and keep their change-specific
        # tests. Compare with the main commit the sync came from, not the second parent: a conflict resolved on the
        # sync PR branch is already inside the second parent.
        first, second = parents.split()[:2]
        upstream = _upstream_main(second, cwd)
        ours = set(_git("diff", "--name-only", first, full, cwd=cwd).splitlines())
        theirs = set(_git("diff", "--name-only", upstream, full, cwd=cwd).splitlines())
        resolved = sorted(f for f in ours & theirs if f)
    elif subject.startswith("Revert "):
        kind = "revert"
    reverts = re.findall(r"(?im)^This reverts commit ([0-9a-f]{7,40})", body) if kind == "revert" else []
    return StagingCommit(
        sha=full, pr=int(pr_match.group(1)) if pr_match else 0, title=subject, author=author,
        owner=owner.group(1) if owner else "", agent=agent.group(1).strip() if agent else "",
        model=model.group(1).strip() if model else "", files=files, dependsOn=depends, tests=tests,
        mergedAt=when.strip(), kind=kind, resolvedFiles=resolved, reverts=reverts)


def _upstream_main(sync_head: str, cwd=None) -> str:
    """The main commit a sync brought in: the newest main commit in the sync head's history (the sync head itself
    for a clean sync; the sync PR branch's starting point when a conflict was resolved on that branch)."""
    for ref in (f"origin/{MAIN_BRANCH}", MAIN_BRANCH):
        try:
            return _git("merge-base", ref, sync_head, cwd=cwd).strip()
        except subprocess.CalledProcessError:
            continue
    return sync_head


def fork_base(head: str, cwd=None) -> str:
    """Where staging forked from main: the window start before the first LKG (never the whole history)."""
    for ref in (f"origin/{MAIN_BRANCH}", MAIN_BRANCH):
        try:
            return _git("merge-base", ref, head, cwd=cwd).strip()
        except subprocess.CalledProcessError:
            continue
    raise RuntimeError(f"no LKG yet and {MAIN_BRANCH} is not available to bound the validation window")


def window(base: str, head: str, cwd=None) -> list:
    """Commits on the staging first-parent chain in (base, head], oldest first."""
    rev_range = f"{base}..{head}" if base else head
    shas = _git("rev-list", "--reverse", "--first-parent", rev_range, cwd=cwd).split()
    return [parse_commit(sha, cwd) for sha in shas]


def _is_ancestor(ancestor: str, sha: str, cwd=None) -> bool:
    return subprocess.run(["git", "merge-base", "--is-ancestor", ancestor, sha], cwd=cwd or _git_dir(),
                          env=_git_env(), capture_output=True).returncode == 0


def _merge_tree(ours: str, theirs: str, cwd=None):
    """Merge `theirs` into `ours` without a worktree (`git merge-tree --write-tree`, git >= 2.38), considering every
    merge base. Returns ("clean", tree, []), ("conflict", tree, conflicting files) or ("unavailable", "", [why]) when
    git is too old or the history the merge needs is missing (shallow checkout)."""
    result = subprocess.run(["git", "merge-tree", "--write-tree", "--name-only", "--no-messages", ours, theirs],
                            cwd=cwd or _git_dir(), env=_git_env(), capture_output=True, text=True, encoding="utf-8",
                            errors="replace")
    lines = [line.strip() for line in (result.stdout or "").splitlines()]
    if result.returncode in (0, 1) and lines and re.fullmatch(r"[0-9a-f]{40,64}", lines[0]):
        if result.returncode == 0:
            return "clean", lines[0], []
        return "conflict", lines[0], sorted({line for line in lines[1:] if line})
    return "unavailable", "", [((result.stderr or "").strip() or f"git merge-tree exited {result.returncode}")[:300]]


def _adds_to_main(sha: str, main: str, cwd=None) -> bool:
    """Whether merging `sha` into `main` changes main's tree. True (with a warning) when it can't be told."""
    status, tree, info = _merge_tree(main, sha, cwd)
    if status == "unavailable":
        print(f"##vso[task.logissue type=warning]cannot tell whether {sha} adds changes to {MAIN_BRANCH} "
              f"(git merge-tree: {info[0]}); treating it as promotable")
        return True
    return status == "conflict" or tree != _git("rev-parse", f"{main}^{{tree}}", cwd=cwd).strip()


SYNC_ONLY_REASON = "sync-only: no changes beyond main"


def _sync_only(sha: str) -> bool:
    """A green head that adds nothing to the current main (only syncs since the last promotion): its LKG still bounds
    validation windows but is not promotable. False (with a warning) when main can't be fetched."""
    try:
        _git("fetch", "--quiet", "origin", MAIN_BRANCH)
    except (subprocess.CalledProcessError, OSError) as error:
        print(f"##vso[task.logissue type=warning]could not fetch {MAIN_BRANCH} to check whether {sha} adds changes "
              f"({str(error)[:200]}); treating it as promotable")
        return False
    return not _adds_to_main(sha, f"origin/{MAIN_BRANCH}")


# ---------------------------------------------------------------- actions


PROMOTION_PIPELINE_ID = int(os.environ["WINUI_PR_PIPELINE_ID"]) if os.environ.get("WINUI_PR_PIPELINE_ID", "").isdigit() else None


def _executor(args, store=None, owners=None, now=None):
    from .executor import Executor

    github, ado, teams = _clients(args)
    pipelines = {name: int(os.environ[var]) for name, var in (("culprit", "STAGING_CULPRIT_PIPELINE_ID"),
                                                              ("revert", "STAGING_REVERT_PIPELINE_ID"))
                 if os.environ.get(var, "").isdigit()}
    return Executor(args.dry_run, github, ado, teams, store, owners or config.load_owners(), now or now_utc(),
                    pipelines)

def _env_flag(name, default):
    value = os.environ.get(name, "")
    return default if value == "" else value.strip().lower() in ("1", "true", "yes", "on")


def _clients(args):
    from . import clients

    github = ado = teams = None
    token = os.environ.get("GATEKEEPER_TOKEN") or os.environ.get("GITHUB_TOKEN")
    if token:
        github = clients.GitHub(token, args.repo, dry_run=args.dry_run)
    ado_token = os.environ.get("SYSTEM_ACCESSTOKEN")
    if ado_token:
        ado = clients.AzureDevOps(os.environ.get("ADO_ORG", "microsoft"), os.environ.get("ADO_PROJECT", "WinUI"),
                                  ado_token, dry_run=args.dry_run)
    webhook = os.environ.get("TEAMS_WEBHOOK_URL")
    if webhook:
        teams = clients.Teams(webhook, dry_run=args.dry_run)
    return github, ado, teams


def _env_secret(name):
    """An env value, ignoring an unexpanded Azure Pipelines macro such as "$(NAME)" for an unset variable."""
    value = os.environ.get(name, "")
    return "" if value.startswith("$(") else value


def _open_store(spec):
    if spec.startswith("azuretable:"):
        token = _env_secret("AGENT_STAGING_STORE_TOKEN")
        return open_store(spec, token_provider=lambda: token)
    if spec.startswith("adogit:"):
        # Pipelines: the job's System.AccessToken. Locally: ADO_TOKEN (store-copy, where AGENT_STAGING_STORE_TOKEN
        # holds the Azure Storage token of the source) or AGENT_STAGING_STORE_TOKEN.
        token = (_env_secret("SYSTEM_ACCESSTOKEN") or _env_secret("ADO_TOKEN")
                 or _env_secret("AGENT_STAGING_STORE_TOKEN"))
        if not token:
            raise ValueError("adogit store needs an Azure DevOps token: SYSTEM_ACCESSTOKEN, ADO_TOKEN or "
                             "AGENT_STAGING_STORE_TOKEN")
        return open_store(spec, token_provider=lambda: token)
    return open_store(spec)


def _store(args):
    spec = args.store or os.environ.get("AGENT_STAGING_STORE") or f"file:{config.REPO_ROOT / 'build/AgentStaging/.state'}"
    store = _open_store(spec)
    if args.dry_run:
        import tempfile
        from .store import snapshot

        return snapshot(store, tempfile.mkdtemp(prefix="agentstaging-dryrun-"))
    return store


# ---------------------------------------------------------------- commands


def cmd_intake(args):
    from . import intake
    from . import clients

    event = _read_json(args.event)
    pr_event = event["pull_request"]
    github = clients.GitHub(os.environ.get("GITHUB_TOKEN", ""), args.repo)
    # Fail closed: a read error or a malformed page becomes an intake failure, never a partial file list.
    files, files_error = [], ""
    try:
        files = github.list_pr_files(pr_event["number"])
        if not isinstance(files, list) or not all(isinstance(f, dict) and f.get("filename") for f in files):
            files, files_error = [], "unexpected response from the PR files API"
    except (clients.ClientError, OSError, ValueError) as exc:
        files_error = str(exc)
    allowlist = {a.strip().lower() for a in os.environ.get("STAGING_AUTHOR_ALLOWLIST", "").split(",") if a.strip()}
    author = pr_event["user"]["login"]
    pr = {
        "number": pr_event["number"], "author": author, "title": pr_event.get("title") or "",
        "body": pr_event.get("body") or "", "labels": [l["name"] for l in pr_event.get("labels", [])],
        "baseRef": pr_event["base"]["ref"], "headRef": pr_event["head"]["ref"],
        "headRepo": (pr_event["head"].get("repo") or {}).get("full_name", ""),
        "files": [{"path": f["filename"], "status": f.get("status", ""), "additions": f.get("additions", 0),
                   "deletions": f.get("deletions", 0), "patch": f.get("patch", ""),
                   "previousPath": f.get("previous_filename", "")} for f in files],
        "changedFiles": pr_event.get("changed_files"),
        "filesError": files_error,
        "authorAllowlisted": author.lower() in allowlist,
        "headSha": pr_event["head"]["sha"],
        "authorAssociation": pr_event.get("author_association", ""),
        "repo": args.repo,
    }
    if pr["headRef"].startswith(SYNC_BRANCH_PREFIX):
        pr.update(_main_diff(github, pr["headSha"]))
    state = PipelineState(killSwitch=not _env_flag("STAGING_INTAKE_ENABLED", True),
                          frozen=_env_flag("STAGING_FROZEN", False))
    banned = [w.strip() for w in os.environ.get("STAGING_BANNED_WORDS", "").splitlines() if w.strip()]
    verdict = intake.evaluate_intake(pr, config.load_policy(), state, banned)
    _summary(f"### {verdict.name}: {verdict.conclusion}\n\n**{verdict.title}**\n\n{verdict.summary}")
    return 0 if verdict.conclusion == "success" else 1


def _main_diff(github, head_sha):
    """{mainDiffFiles} (files where a sync PR's head differs from main) or {mainDiffError}; never a partial list."""
    from . import clients

    try:
        comparison = github.compare(MAIN_BRANCH, head_sha)
    except (clients.ClientError, OSError, ValueError) as exc:
        return {"mainDiffError": str(exc)}
    files = comparison.get("files") if isinstance(comparison, dict) else None
    if not isinstance(files, list) or not all(isinstance(f, dict) and f.get("filename") for f in files):
        return {"mainDiffError": "unexpected response from the compare API"}
    return {"mainDiffFiles": [{"path": f["filename"], "additions": f.get("additions", 0),
                               "deletions": f.get("deletions", 0), "previousPath": f.get("previous_filename", "")}
                              for f in files]}


LOCK_KEY = "validation"
LOCK_STALE_HOURS = 6


def acquire_validation_lock(store, run_id, now, holder_status=None):
    """One validation run at a time across stages (ADO exclusive locks are released between stages).

    `holder_status(run_id)` returns "running", "completed" or None (unknown). A running holder keeps the lock however
    old it is (a long build must not be validated twice); a completed holder that never released (crashed) gives it up
    at once. Unknown falls back to the LOCK_STALE_HOURS age.
    """
    from datetime import timedelta
    from .models import parse_iso
    from .store import ConflictError

    stored = store.get("locks", LOCK_KEY)
    record = {"runId": str(run_id), "at": utc_iso(now), "released": False}
    if stored is None:
        try:
            store.create("locks", LOCK_KEY, record)
            return True, ""
        except ConflictError:
            return False, "another validation run took the lock"
    held = stored.value
    holder = held.get("runId")
    status = None
    if not held.get("released") and holder != str(run_id) and holder_status is not None:
        try:
            status = holder_status(holder)
        except Exception:  # noqa: BLE001 - unknown status falls back to the age rule
            status = None
    aged = parse_iso(held["at"]) + timedelta(hours=LOCK_STALE_HOURS) < now
    stale = status == "completed" or (status is None and aged)
    if held.get("released") or stale or holder == str(run_id):
        try:
            store.replace("locks", LOCK_KEY, record, stored.etag)
            return True, f"took over the lock of finished run {holder}" if stale and not held.get("released") else ""
        except ConflictError:
            return False, "another validation run took the lock"
    return False, f"validation run {holder} is in progress"


def _ado_run_status(ado):
    """holder_status for acquire_validation_lock, backed by the ADO build API."""
    if ado is None:
        return None

    def status(run_id):
        if not str(run_id).isdigit():
            return None
        build = ado.get_build(int(run_id)) or {}
        state = str(build.get("status", "")).lower()
        if not state:
            return None
        return "completed" if state == "completed" else "running"
    return status


def release_validation_lock(store, run_id, now, reason=""):
    """Release the lock only while it still names `run_id`; the ETag write never touches another run's lock."""
    from .store import ConflictError

    for _ in range(3):
        stored = store.get("locks", LOCK_KEY)
        if not stored or stored.value.get("runId") != str(run_id):
            return
        released = dict(stored.value, released=True, releasedAt=utc_iso(now), releaseReason=reason)
        try:
            store.replace("locks", LOCK_KEY, released, stored.etag)
            return
        except ConflictError:
            continue  # reread: someone else wrote the lock; release only if it is still ours
    raise RuntimeError(f"could not release the validation lock for run {run_id}")


def claim_validation_lock(store, run_id, now, last_recorded=lambda: ""):
    """Returns how `run_id` (re)took the lock for its Finish ("named" or "after-skip"), or "" when refused, as one
    ETag write that competes atomically with a Plan's takeover; a refusal writes nothing. "named": the lock still
    names this run (released or not: any other run that validated since would have taken it). "after-skip": the lock
    is released by another run and `last_recorded()` (read after the lock) still names this run, so that run took
    the lock and skipped (a run records before it releases). The claim refreshes `at`, so it is never stale.
    """
    from .store import ConflictError

    stored = store.get("locks", LOCK_KEY)
    if not stored:
        return ""
    named = stored.value.get("runId") == str(run_id)
    after_skip = (not named and stored.value.get("releaseReason") == "plan-skip"
                  and last_recorded() == str(run_id))
    if not (named or after_skip):
        return ""
    claimed = {"runId": str(run_id), "at": utc_iso(now), "released": False,
               "claims": int(stored.value.get("claims") or 0) + 1}
    try:
        store.replace("locks", LOCK_KEY, claimed, stored.etag)
        return "named" if named else "after-skip"
    except ConflictError:
        return ""


def cmd_validation_plan(args):
    from . import area_tests, controller

    store = _store(args)
    state = load_state(store)
    run, reason = controller.should_run(state, args.head, now_utc(), force=args.force)
    lock_run_id = ""
    if run and args.run_id:
        _, ado, _ = _clients(args)
        locked, why = acquire_validation_lock(store, args.run_id, now_utc(), _ado_run_status(ado))
        if not locked:
            run, reason = False, why
        else:
            try:
                state = load_state(store)
                # Actions a failed Finish left for the last recorded run still match the current state: run them now,
                # so taking over its lock never loses them (they are dropped one by one as they run).
                if state.lastRunId and state.lastRunId != str(args.run_id):
                    _drain_pending_actions(store, _executor(args, store), state.lastRunId)
                # A Finish may have recorded this head between the first read and taking the lock: decide again.
                run, reason = controller.should_run(state, args.head, now_utc(), force=args.force)
            except Exception:
                release_validation_lock(store, args.run_id, now_utc(), reason="plan-failed")
                raise
            if run:
                # Under --dry-run the lock lives in a scratch copy, so there is no lease for Finish to check.
                lock_run_id = "" if args.dry_run else str(args.run_id)
            else:
                release_validation_lock(store, args.run_id, now_utc(), reason="plan-skip")
    commits = window(state.lkgSha or fork_base(args.head), args.head) if run else []
    selectors = set()
    if commits:
        area_owners = config.load_area_owners()
        tests_map = config.load_area_tests()
        for commit in commits:
            if commit.kind == "sync":
                # main's PR pipeline validated what main brought in; only staging's own edits in the merge
                # (conflict resolutions) select change-specific tests.
                selectors.update(area_tests.selectors_for_files(commit.resolvedFiles, area_owners, tests_map))
                continue
            selectors.update(area_tests.selectors_for_files(commit.files, area_owners, tests_map))
            selectors.update(commit.tests)
    from .bvt_admission import bvt_query

    plan = {"run": run, "reason": reason, "headSha": args.head, "lkgSha": state.lkgSha,
            "window": [c.to_dict() for c in commits], "selectors": sorted(selectors),
            "bvtQuery": bvt_query(config.load_bvt_manifest()), "lockRunId": lock_run_id}
    _write_json(args.out, plan)
    print(f"##vso[task.setvariable variable=StagingRun;isOutput=true]{'true' if run else 'false'}")
    print(f"plan: run={run} reason={reason} window={len(commits)} selectors={len(selectors)}")
    return 0


def _load_legs(results_dir):
    legs, failures, build_errors, infra = {}, [], [], []
    for path in sorted(Path(results_dir).rglob("leg.json")):
        leg = _read_json(path)
        arch = leg["arch"]
        current = legs.setdefault(arch, LegResult().to_dict())
        for key in ("build", "bvt", "changeTests"):
            if leg.get(key):
                if current.get(key) in ("fail",):
                    continue
                current[key] = leg[key]
        failures += [TestFailure.from_dict(dict(f, arch=f.get("arch", arch))).to_dict() for f in leg.get("failures", [])]
        build_errors += leg.get("buildErrors", [])
        if leg.get("infraReason"):
            infra.append(f"{arch}: {leg['infraReason']}")
    return legs, failures, build_errors, "; ".join(infra)


def _incomplete_jobs(results_dir):
    """Test jobs that did not finish: per-leg markers and the summary's job-outcome check."""
    out = []
    for path in sorted(Path(results_dir).rglob("leg.json")):
        marker = (_read_json(path).get("incomplete") or "").strip()
        if marker and marker not in out:
            out.append(marker)
    for path in sorted(Path(results_dir).rglob("summary.json")):
        try:
            marker = (_read_json(path).get("incompleteJobs") or "").strip()
        except (OSError, ValueError, AttributeError):
            marker = ""
        if marker and marker not in out:
            out.append(marker)
    return out


def _change_tests_run(results_dir):
    for path in sorted(Path(results_dir).rglob("summary.json")):
        try:
            return list(_read_json(path).get("changeTestsRun") or [])
        except (OSError, ValueError, AttributeError):
            continue
    return []


def _lkg_record(store, sha):
    """The newest LKG record for `sha` (a dict), or None."""
    records = [s.value for _, s in store.list("lkg") if s.value.get("sha") == sha] if sha else []
    return max(records, key=lambda v: v.get("createdAt", ""), default=None)


def build_validation_run(plan, results_dir, run_id, url, now, known=()):
    """The run's result; change-test failures the LKG already has (`known`, see baseline.apply) do not fail it."""
    from . import ARCHITECTURES, TEST_ARCHITECTURES, baseline

    legs, failures, build_errors, infra = _load_legs(results_dir)
    missing = [a for a in ARCHITECTURES if a not in legs]
    if missing and not infra:
        infra = "missing leg results for " + ", ".join(missing)
    passed = (not missing and not failures and not build_errors and not infra
              and all(legs[a].get("build") == "pass" for a in ARCHITECTURES)
              and all(legs[a].get("bvt") == "pass" and legs[a].get("changeTests") in ("pass", "none")
                      for a in TEST_ARCHITECTURES))
    run = ValidationRun(
        runId=str(run_id), sha=plan["headSha"], lkgSha=plan.get("lkgSha", ""),
        result=RESULT_PASS if passed else RESULT_FAIL, window=plan.get("window", []), legs=legs,
        failures=failures, buildErrors=build_errors, infraReason=infra,
        selectorsRun=plan.get("selectors", []), changeTestsRun=_change_tests_run(results_dir),
        incompleteJobs=_incomplete_jobs(results_dir), finishedAt=utc_iso(now), url=url)
    return baseline.apply(run, known)


def cmd_validation_finish(args):
    from . import classifier

    store = _store(args)
    now = now_utc()
    try:
        plan = _read_json(args.plan)
        lease = plan.get("lockRunId")
        claim = claim_validation_lock(store, lease, now, lambda: load_state(store).lastRunId) if lease else "unleased"
        if not claim:
            # A retried Finish after another run took the lock (or recorded since) must not touch state, the LKG or
            # the lock.
            print(f"##vso[task.logissue type=error]run {lease} no longer holds the validation lock; nothing recorded")
            return 1
        known = (_lkg_record(store, plan.get("lkgSha", "")) or {}).get("knownFailures") or []
        run = build_validation_run(plan, args.results, args.run_id, args.url, now, known)
        if run.baselinePending and _decided_regression(store, run):
            # The LKG already passed these tests: a regression, so the usual ladder (revert proposal, stall) applies.
            run.baselinePending = False
        owners = config.load_owners()
        state = load_state(store)
        saved = store.get("runs", run.runId)
        recorded = state.lastRunId == str(run.runId) and saved is not None
        if recorded and _results_key(saved.value) != _results_key(run.to_dict()):
            # Replacing a recorded result would have to revoke an LKG or tag and keep undelivered notifications;
            # new results get a new run instead.
            print(f"##vso[task.logissue type=error]run {run.runId} is already recorded with other results (jobs were "
                  "rerun); nothing recorded. Queue a new validation run (`/staging run-now`) instead.")
            release_validation_lock(store, args.run_id, now)
            return 1
        if recorded:
            # This Finish already recorded these results; only actions that have not run yet are left.
            print(f"run {run.runId} is already recorded with these results; resuming its remaining actions")
            run.result, run.failureType = saved.value.get("result", run.result), saved.value.get("failureType")
            new_state, actions = state, _replayable(list(saved.value.get("pendingActions") or []), state)
            # The earlier Finish may have failed between saving the state and counting its notifications as sent.
            _mark_notified(store, actions)
        else:
            if run.result == RESULT_FAIL:
                run.failureType = classifier.classify_run(run, classifier.DEFAULT_INFRA_SIGNATURES)
            new_state, actions = _record_validation_run(store, run, state, owners, now)
        _write_json(args.out, run.to_dict())
        _run_actions(store, _executor(args, store, owners, now), run.runId, actions)
    except Exception:
        # Never leave the lock held until it goes stale (6 h); a retry of this same Finish can take it back
        # (claim_validation_lock) unless another run has taken it since. The original error is the one to surface,
        # so a release failure here is only logged.
        try:
            release_validation_lock(store, args.run_id, now, reason="finish-failed")
        except Exception as error:  # noqa: BLE001
            print(f"##vso[task.logissue type=warning]could not release the validation lock: {error}")
        raise
    release_validation_lock(store, args.run_id, now)
    print(f"run {run.runId}: {run.result} ({run.failureType or 'ok'}); "
          f"consecutiveFailures={new_state.consecutiveFailures} stalled={new_state.stalled}")
    return 0 if run.result == RESULT_PASS else 1


def _decided_regression(store, run):
    """Whether an open incident already decided (LKG probe) that one of the run's failing tests is a regression."""
    from . import incidents

    failing = {(f.get("test"), f.get("arch")) for f in run.failures}
    for _, stored in store.list("incidents"):
        value = stored.value
        if value.get("state") in incidents.TERMINAL or value.get("baselineDecided") != "regression":
            continue
        earlier = store.get("runs", value.get("runId", ""))
        if failing & {(f.get("test"), f.get("arch")) for f in ((earlier.value if earlier else {}).get("failures") or [])}:
            return True
    return False


def _results_key(run_dict):
    """What a run measured; equal keys mean a retry of the same Finish rather than new job results."""
    # Failures and known LKG failures together: the split depends on the LKG's evidence, which a probe may extend
    # between a Finish and its retry.
    measured = sorted((run_dict.get("failures") or []) + (run_dict.get("knownFailures") or []),
                      key=lambda f: json.dumps(f, sort_keys=True))
    return json.dumps({"legs": run_dict.get("legs"), "failures": measured, "buildErrors": run_dict.get("buildErrors"),
                       "infraReason": run_dict.get("infraReason")}, sort_keys=True)


def _run_actions(store, executor, run_id, actions):
    """Run a recorded run's actions in order, dropping each from its `pendingActions` once it ran."""
    for done, action in enumerate(actions, 1):
        executor.run([action])
        store.update("runs", str(run_id), lambda v, rest=actions[done:]: dict(v, pendingActions=rest), default={})


def _drain_pending_actions(store, executor, run_id):
    saved = store.get("runs", str(run_id))
    pending = list((saved.value.get("pendingActions") or []) if saved else [])
    if not pending:
        return
    if not executor.dry_run and None in (executor.github, executor.ado, executor.teams):
        # Some actions are no-ops without their client, and once a newer run is recorded nothing would come back to
        # these: stop instead of validating past them.
        raise RuntimeError(f"{len(pending)} action(s) of run {run_id} are still pending and this step lacks the "
                           "GitHub, ADO or Teams client to run them")
    print(f"running {len(pending)} action(s) left pending by run {run_id}")
    _run_actions(store, executor, run_id, _replayable(pending, load_state(store)))


# Actions that only re-apply what the recorded validation state already holds (frozen, stalled).
STATE_ACTIONS = {"freeze", "disable-schedule", "set-variable"}


def _replayable(pending, state):
    """Pending actions as they may run later: the state may have changed since they were recorded (an operator's
    `/staging resume` or unfreeze), so actions that only re-apply recorded state are dropped and the frozen variable
    is synced from the current state instead."""
    kept = [a for a in pending if a.get("type") not in STATE_ACTIONS]
    if len(kept) != len(pending):
        # First, so intake sees the current freeze even if a later notification or queue call fails.
        kept.insert(0, {"type": "set-variable", "name": "STAGING_FROZEN", "value": "true" if state.frozen else "false"})
    return kept


def _record_validation_run(store, run, state, owners, now):
    """Persist a finished run (incident, notifications, LKG record, state); returns the new state and actions."""
    from . import controller, incidents, lkg, notify

    new_state, actions = controller.on_run_finished(state, run, owners)
    if run.result == RESULT_PASS and lkg.qualifies(run)[0]:
        record = lkg.make_record(run, parse_iso(run.finishedAt))
        if _sync_only(record.sha):
            # Still the LKG for validation windows and culprit search (state.lkgSha); only promotion skips it.
            record.promotable, record.notPromotableReason = False, SYNC_ONLY_REASON
        from . import baseline
        previous = (_lkg_record(store, run.lkgSha) or {}).get("knownFailures") or []
        record.knownFailures = baseline.inherit(previous, run.knownFailures, run.changeTestsRun)
        store.update("lkg", record.tag, lambda _: record.to_dict(), default={})
        actions = [a for a in actions if a.get("type") != "tag-lkg"] + [
            {"type": "tag-lkg", "tag": record.tag, "sha": record.sha}]
    if run.result == RESULT_FAIL:
        incident = incidents.open_or_attach(store, run, now)
        actions = [dict(a, incident=incident.id) for a in actions
                   if not (a["type"] == "create-ado-task"
                           or (a["type"] == "notify" and a.get("stage") in ("failure", "infra", "stalled")))]
        if incident.runId == run.runId and len(incident.history) == 1 and run.failureType in PRODUCT_FAILURES \
                and not any(a["type"] == "culprit-search" for a in actions):
            # A new failure while frozen (a different cluster from the open incident) has no culprit to revert yet:
            # search for its own culprit instead of asking to approve a revert of an incident that has none.
            actions = [a for a in actions if a["type"] != "revert" and a.get("stage") != "revert"]
            actions.append({"type": "culprit-search", "runId": run.runId, "sha": run.sha, "lkgSha": run.lkgSha,
                            "incident": incident.id, "failureType": run.failureType})
        notes = notify.incident_notifications(incident, run, owners, config.load_area_tests(),
                                              area_owners=config.load_area_owners(), stalled=new_state.stalled, now=now)
        for note in notes:
            if note.channel == "ado-task":
                actions.append({"type": "create-ado-task", "key": incident.id, "incident": incident.id,
                                "tags": note.tags, "areaPath": note.areaPath, "runId": run.runId, "sha": run.sha,
                                "failureType": run.failureType, "culprits": incident.culprits,
                                "suspects": incident.suspects})
            else:
                actions.append({"type": "notify", "channel": note.channel, "title": note.title, "body": note.body,
                                "pr": note.target, "card": notify.teams_card(note) if note.channel == "teams" else None,
                                "incident": incident.id})
            actions[-1]["dedupeKey"] = note.dedupeKey
    actions.append({"type": "set-variable", "name": "STAGING_FROZEN", "value": "true" if new_state.frozen else "false"})
    # Durable identity per action (run id and index) and the time it was recorded, so queueing is idempotent.
    actions = [dict(a, actionKey=f"{run.runId}:{i}", actionAt=utc_iso(now)) for i, a in enumerate(actions)]
    # The run record keeps the actions until they all ran, so a retried Finish can resume them without recording again.
    store.update("runs", run.runId, lambda _: dict(run.to_dict(), pendingActions=actions), default={})
    save_state(store, new_state, state)
    # Only now are the notifications counted as sent: a retry that has to record again (a failed save above) prepares
    # them again instead of suppressing them and replacing the prepared actions.
    _mark_notified(store, actions)
    return new_state, actions


def _mark_notified(store, actions):
    """Add the dedupe keys of prepared incident notifications to their incidents."""
    keys = {}
    for action in actions:
        if action.get("incident") and action.get("dedupeKey"):
            keys.setdefault(action["incident"], set()).add(action["dedupeKey"])
    for incident_id, new in keys.items():
        store.update("incidents", incident_id,
                     lambda v, k=new: dict(v, notifications=sorted(set(v.get("notifications", [])) | k)))


def cmd_lkg(args):
    from . import lkg

    store = _store(args)
    from .models import LkgRecord

    records = [LkgRecord.from_dict(s.value) for _, s in store.list("lkg")]
    latest = lkg.latest_promotable(records)
    if latest is None:
        print("no LKG yet", file=sys.stderr)
        return 1
    if args.out:
        _write_json(args.out, latest.to_dict())
    print(latest.sha)
    return 0


def cmd_sync_main(args):
    from . import notify

    state = load_state(_store(args))
    if state.killSwitch:
        print(f"kill switch on; skipping the sync from {MAIN_BRANCH}: {state.killSwitchReason}")
        return 0
    if state.frozen:
        # A sync adds commits to a red window and makes recovery and culprit search harder; resume after a green run.
        print(f"{STAGING_BRANCH} is frozen; skipping the sync from {MAIN_BRANCH}")
        return 0
    _git("fetch", "--quiet", "origin", MAIN_BRANCH, STAGING_BRANCH)
    behind = _git("rev-list", "--count", f"origin/{STAGING_BRANCH}..origin/{MAIN_BRANCH}").strip()
    if behind == "0":
        print("main has no new commits for staging; skipping")
        return 0
    stamp = now_utc().strftime("%Y%m%d-%H%M")
    _git("checkout", "--quiet", "-B", f"{SYNC_BRANCH_PREFIX}{stamp}", f"origin/{STAGING_BRANCH}")
    merge = subprocess.run(["git", "merge", "--no-ff", "--no-edit", "-m",
                            f"Merge main into {STAGING_BRANCH} ({behind} commits)", f"origin/{MAIN_BRANCH}"],
                           cwd=_git_dir(), env=_git_env(), capture_output=True, text=True, encoding="utf-8",
                           errors="replace")
    if merge.returncode == 0:
        if args.dry_run:
            print(f"[dry-run] push merge of {behind} main commits to {STAGING_BRANCH}")
            return 0
        _git("push", "origin", f"HEAD:refs/heads/{STAGING_BRANCH}")
        print(f"merged {behind} main commits into {STAGING_BRANCH}")
        return 0
    output = (merge.stdout or "") + (merge.stderr or "")
    # Unmerged index entries, not the (localized) "CONFLICT" text, identify a content conflict.
    unmerged = subprocess.run(["git", "ls-files", "--unmerged"], cwd=_git_dir(), capture_output=True, text=True,
                              encoding="utf-8", errors="replace").stdout.strip()
    in_progress = subprocess.run(["git", "rev-parse", "-q", "--verify", "MERGE_HEAD"], cwd=_git_dir(),
                                 capture_output=True).returncode == 0
    if in_progress:
        subprocess.run(["git", "merge", "--abort"], cwd=_git_dir(), env=_git_env(), capture_output=True)
    if not unmerged:
        # Not a content conflict (for example no git identity): fail the run instead of opening a conflict PR.
        print(f"##vso[task.logissue type=error]git merge failed without conflicts:\n{output.strip()}", file=sys.stderr)
        return 2
    print(output.strip())
    github, _, teams = _clients(args)
    branch = f"{SYNC_BRANCH_PREFIX}{stamp}"
    actions = [{"type": "open-sync-pr", "branch": branch, "behind": behind}]
    owners = config.load_owners()
    body = (f"Daily main -> {STAGING_BRANCH} sync has conflicts ({behind} commits). A pipeline owner must resolve "
            f"them on `{branch}` and merge with a merge commit (never squash).")
    if args.dry_run:
        print(f"[dry-run] {actions}")
        print(body)
        return 1
    _git("push", "origin", f"origin/{MAIN_BRANCH}:refs/heads/{branch}")
    pr = github.create_pr(head=branch, base=STAGING_BRANCH, title=f"[Sync] main -> staging {stamp} (conflicts)",
                          body=body)
    if teams:
        teams.post_card(notify.teams_card(notify.Notification(
            channel="teams", audience=[owners.get("namedContact", "")], title="Staging sync conflict",
            body=f"{body}\n{pr.get('html_url', '')}", severity="high", dedupeKey=f"sync-{stamp}", incidentId="")))
    return 1


MAX_PROMOTION_REVIEWERS = 15


def promotion_reviewers(commits, area_owners, exclude=()):
    """Area experts for a promotion PR (WI-51): reviewers of every area the batch touches, Tier 1 areas first."""
    from . import area_tests

    files = sorted({f for c in commits for f in c.files})
    touched = set(area_tests.areas_for_files(files, area_owners))
    areas = sorted((a for a in area_owners.get("areas", []) if a["id"] in touched),
                   key=lambda a: (not str(a.get("tier", "")).startswith("Tier 1"), a["id"]))
    excluded = {e.lower() for e in exclude if e}
    out = []
    for area in areas:
        for login in area.get("reviewers", []):
            if login.lower() not in excluded and login.lower() not in {o.lower() for o in out}:
                out.append(login)
    return out[:MAX_PROMOTION_REVIEWERS]


BOT_LOGINS = {"copilot", "github-actions"}
MAX_AUTHOR_REVIEWERS = 10


def _is_bot(login):
    login = str(login or "").lower()
    return login.endswith("[bot]") or login in BOT_LOGINS


def promotion_authors(github, commits, exclude=()):
    """{PR: GitHub logins that wrote it}: its `PR-Owner:` and the staging PR's author, without bots or the automation's
    own account. Without GitHub (dry run, or the PR can't be read) only the trailer is used."""
    excluded = {str(e).lower() for e in exclude if e}
    out = {}
    for c in commits:
        if not c.pr:
            continue
        logins = [c.owner] if c.owner else []
        if github is not None:
            try:
                logins.append(((github.get_pr(c.pr) or {}).get("user") or {}).get("login") or "")
            except Exception as error:  # the trailer, if any, still names the author
                print(f"##vso[task.logissue type=warning]could not read the author of #{c.pr}: {str(error)[:200]}")
        kept = []
        for login in logins:
            if login and not _is_bot(login) and login.lower() not in excluded \
                    and login.lower() not in {k.lower() for k in kept}:
                kept.append(login)
        if kept:
            out[c.pr] = kept
    return out


def promotion_review_requests(authors, experts):
    """Authors of the promoted PRs first (at most MAX_AUTHOR_REVIEWERS, so area experts, whose approvals are the ones
    that count, always get slots), then the experts, within GitHub's reviewer limit."""
    lowered = {a.lower() for a in authors}
    picked = list(authors[:MAX_AUTHOR_REVIEWERS]) + [e for e in experts if e.lower() not in lowered]
    return picked[:MAX_PROMOTION_REVIEWERS]


def _request_promotion_reviewers(github, number, reviewers):
    """Request all reviewers at once; when GitHub refuses the batch (e.g. an author without repository access),
    request them one by one so everyone else is still requested."""
    if not reviewers:
        return
    try:
        github.request_reviewers(number, reviewers)
        return
    except Exception:
        pass
    for login in reviewers:
        try:
            github.request_reviewers(number, [login])
        except Exception as error:
            print(f"##vso[task.logissue type=warning]could not request @{login} on promotion PR #{number}: "
                  f"{str(error)[:200]}")


def _notify_promotion_authors(github, number, manifest):
    """Tell each promoted PR's authors on their own PR (GitHub emails the mention) that it is in promotion PR #N."""
    for p in manifest["prs"]:
        if not p.get("pr") or not p.get("authors"):
            continue
        body = (" ".join("@" + a for a in p["authors"]) + f" your change #{p['pr']} is included in promotion PR "
                f"#{number} ({manifest['title']}) to `{MAIN_BRANCH}`. You are requested as a reviewer there: please "
                "check that your change looks right and comment on that PR if anything is wrong. Approvals from authors "
                "of the promoted PRs do not count toward its 2 required approvals.")
        try:
            github.create_comment(p["pr"], body)
        except Exception as error:
            print(f"##vso[task.logissue type=warning]could not notify the authors of #{p['pr']}: {str(error)[:200]}")


def github_login(github):
    try:
        return (github.http.request("GET", f"{github.api}/user") or {}).get("login", "")
    except Exception:  # App installation tokens cannot read /user
        return ""


PROMOTION_STALE_WORKING_DAYS = 3


def _alert_if_promotion_stale(args, store, state, merged, records, now, reason):
    """Notify the pipeline owner once per IST day when nothing reached main for PROMOTION_STALE_WORKING_DAYS
    working days (since the last merged promotion, or the first LKG before any promotion)."""
    from . import promotion

    since = merged[-1].get("mergedAt") if merged else min((r.createdAt for r in records if r.createdAt), default="")
    days = promotion.working_days_since(since or None, now)
    today = now.astimezone(promotion.IST).date().isoformat()
    if days < PROMOTION_STALE_WORKING_DAYS or state.promotionStaleNotifiedOn == today:
        return
    executor = _executor(args, store, now=now)
    executor.run([{"type": "notify", "stage": "promotion-stale", "recipients": ["pipeline-owner"],
                   "title": f"No promotion to {MAIN_BRANCH} for {days} working days",
                   "body": f"Nothing has been promoted from {STAGING_BRANCH} to {MAIN_BRANCH} for {days} working "
                           f"days. Today's cut was skipped: {reason}."}])
    if not args.dry_run:
        store.update("state", "pipeline", lambda v: dict(v, promotionStaleNotifiedOn=today), default={})


def cmd_promotion_cut(args):
    from . import lkg, promotion

    store = _store(args)
    now = now_utc()
    state = load_state(store)
    from .models import LkgRecord
    records = [LkgRecord.from_dict(s.value) for _, s in store.list("lkg")]
    latest = lkg.latest_promotable(records)
    promotions = [(k, s.value) for k, s in store.list("promotions")]
    # A promotion stopped on an unexpected head is still open on GitHub, waiting for `/promotion amend` or a close.
    open_promotions = [v for _, v in promotions if v.get("state") in ("open", "stopped")]
    merged = sorted((v for _, v in promotions if v.get("state") == "merged"), key=lambda v: v.get("mergedAt", ""))
    last = merged[-1].get("lkgSha", "") if merged else ""
    last_cut = max((v.get("openedAt", "") for _, v in promotions), default="")
    recut_keys = [k for k, v in promotions if v.get("recutRequested") and not v.get("recutDone")]
    cut_shas = {v.get("lkgSha") for _, v in promotions if v.get("lkgSha")}
    ok, reason = promotion.should_cut(state, latest, open_promotions[0] if open_promotions else None, now,
                                      config.load_owners(), last_promoted_sha=last, last_cut_at=last_cut or None,
                                      recut=bool(recut_keys), cut_shas=cut_shas)
    print(f"promotion cut: {ok} ({reason})")
    if not ok:
        _alert_if_promotion_stale(args, store, state, merged, records, now, reason)
        return 0
    _git("fetch", "--quiet", "origin", MAIN_BRANCH, STAGING_BRANCH)
    main_head = _git("rev-parse", f"origin/{MAIN_BRANCH}").strip()
    # Merge main into the LKG once: it tells whether the LKG adds anything to main and gives the promotion branch.
    status, tree, conflicts = _merge_tree(latest.sha, main_head)
    if status == "unavailable":
        print(f"##vso[task.logissue type=warning]git merge-tree failed ({conflicts[0]}); the promotion branch is the "
              f"LKG itself, without {MAIN_BRANCH} merged in")
        conflicts = []
    elif status == "clean" and tree == _git("rev-parse", f"{main_head}^{{tree}}").strip():
        reason = f"nothing to promote: {latest.tag} adds no changes to {MAIN_BRANCH}"
        print(f"promotion cut: False ({reason})")
        if not args.dry_run:
            store.update("lkg", latest.tag, lambda v: dict(v, promotable=False, notPromotableReason=reason))
        _alert_if_promotion_stale(args, store, state, merged, records, now, reason)
        return 0
    # The manifest starts at the last promoted LKG: after a sync and a true-merged promotion main and staging
    # criss-cross, and merge-base may pick an older base whose window repeats already promoted PRs.
    base = (last if last and _is_ancestor(last, latest.sha)
            else _git("merge-base", f"origin/{MAIN_BRANCH}", latest.sha).strip())
    window_commits = window(base, latest.sha)
    ejected = {p for _, v in promotions for p in v.get("ejectedPrs") or []}
    still_ejected = promotion.ejected_in_window([c for c in window_commits if c.kind != "sync"], ejected)
    if still_ejected:
        reason = (f"LKG {latest.tag} still contains ejected PR(s) " + ", ".join(f"#{p}" for p in still_ejected)
                  + f"; revert them on {STAGING_BRANCH} first")
        print(f"promotion cut: False ({reason})")
        _alert_if_promotion_stale(args, store, state, merged, records, now, reason)
        return 0
    commits = promotion.promoted_commits(window_commits, ejected)
    github = None if args.dry_run else _clients(args)[0]
    me = github_login(github) if github is not None else ""
    authors = promotion_authors(github, commits, exclude={me})
    area_owners = config.load_area_owners()
    manifest = promotion.build_manifest(latest, commits, [], area_owners=area_owners, authors=authors)
    # The branch is the LKG with main merged in (first parent the LKG), so the PR diff is exactly what staging adds;
    # on a conflict it is the LKG itself and the PR a draft until an owner resolves it.
    head = latest.sha
    if status == "conflict":
        manifest["conflictsWithMain"] = conflicts
    elif status == "clean" and not _is_ancestor(main_head, latest.sha):
        head = _git("commit-tree", tree, "-p", latest.sha, "-p", main_head, "-m",
                    f"Merge {MAIN_BRANCH} into promotion of {latest.tag}").strip()
    body = promotion.render_pr_body(manifest)
    record = {"branch": manifest["branch"], "lkgTag": latest.tag, "lkgSha": latest.sha, "state": "open",
              "openedAt": utc_iso(now), "attempts": 0, "manifest": manifest, "authors": manifest["authors"]}
    if conflicts:
        # The cut already reports these files; the monitor's refresh would only report them again.
        record.update(conflictsWithMain=conflicts, refreshStopped=True)
    if args.dry_run:
        print(f"[dry-run] push {head} to refs/heads/{manifest['branch']}")
        print(manifest["title"])
        print(body)
        return 0
    _git("push", "origin", f"{head}:refs/heads/{manifest['branch']}")
    pr = github.create_pr(head=manifest["branch"], base=MAIN_BRANCH, title=manifest["title"], body=body,
                          draft=bool(conflicts))
    record["pr"] = pr["number"]
    record["expectedHeadSha"] = head
    store.create("promotions", manifest["branch"], record)
    github.add_labels(pr["number"], ["promotion"])
    experts = promotion_reviewers(commits, area_owners, exclude={me, *manifest["authors"]})
    _request_promotion_reviewers(github, pr["number"], promotion_review_requests(manifest["authors"], experts))
    _notify_promotion_authors(github, pr["number"], manifest)
    for key in recut_keys:
        store.update("promotions", key, lambda v: dict(v, recutDone=True))
    return 0


def _deliver_merge_alerts(store, executor, key):
    """Deliver a merged promotion's pending alerts one by one, dropping each only once it was sent. A failure (e.g.
    Teams unavailable) leaves it and the rest pending for the next poll instead of losing them."""
    while True:
        pending = (store.get("promotions", key).value or {}).get("mergeAlertsPending") or []
        if not pending:
            return
        try:
            executor.run(pending[:1])
        except Exception as error:  # retried on the next poll
            print(f"##vso[task.logissue type=warning]promotion {key}: alert not delivered yet ({str(error)[:200]}); "
                  "retrying on the next poll")
            return
        store.update("promotions", key,
                     lambda v: dict(v, mergeAlertsPending=(v.get("mergeAlertsPending") or [])[1:]))


def cmd_promotion_monitor(args):
    from . import monitor

    store = _store(args)
    now = now_utc()
    state = load_state(store)
    if state.killSwitch:
        # No merges, reruns, comments or notifications; operator commands (process-requests) still run.
        print(f"kill switch on; promotion monitoring skipped: {state.killSwitchReason}")
        return 0
    executor = _executor(args, store, now=now)
    github, ado = executor.github, executor.ado
    main_status = _main_status(ado)
    refreshed = False
    for key, stored in store.list("promotions"):
        record = stored.value
        if record.get("mergeAlertsPending"):
            # A merged promotion's alerts stay pending until delivered; retry the rest on every poll.
            _deliver_merge_alerts(store, executor, key)
        if record.get("state") not in ("open", "stopped") or not record.get("pr"):
            continue
        pr = github.get_pr(record["pr"])
        if pr.get("merged"):
            fields, alerts = monitor.on_promotion_merged(record["pr"], pr.get("merge_commit_sha") or "",
                                                         _commit_parents(github, pr.get("merge_commit_sha")))
            store.update("promotions", key, lambda v: dict(v, state="merged", mergedAt=utc_iso(now),
                                                           mergeAlertsPending=alerts, **fields))
            store.update(STATE_TABLE, STATE_KEY, lambda v: dict(v, promotionAttempts=0),
                         default=PipelineState().to_dict())
            _deliver_merge_alerts(store, executor, key)
            continue
        if pr.get("state") == "closed":
            store.update("promotions", key, lambda v: dict(v, state="closed"))
            continue
        if record.get("state") == "stopped":
            # Only closing it or `/promotion amend` (which reopens monitoring) moves a stopped promotion on.
            continue
        if not refreshed and (pr.get("mergeable") is False or pr.get("mergeable_state") == "dirty") \
                and not record.get("refreshStopped"):
            # At most one refresh per poll; the next poll monitors the refreshed head.
            refreshed = True
            if _refresh_promotion(store, executor, key, record, pr, now, args.dry_run):
                continue
            record = store.get("promotions", key).value
        pr_view = {"number": record["pr"], "approvals": github.list_approval_reviews(record["pr"]),
                   "requiredApprovals": 2, "draft": bool(pr.get("draft")),
                   "batchAuthors": record.get("authors") or (record.get("manifest") or {}).get("authors") or [],
                   "requiredChecks": list(executor.owners.get("promotionRequiredChecks") or []),
                   "unresolvedThreads": _unresolved_threads(github, record["pr"]),
                   "mergeable": pr.get("mergeable"), "headSha": pr["head"]["sha"],
                   "mergeCommitSha": pr.get("merge_commit_sha") or "",
                   "expectedHeadSha": record.get("expectedHeadSha", ""), "openedAt": record.get("openedAt", ""),
                   "checks": github.list_check_conclusions(pr["head"]["sha"])}
        runs = (ado.builds_with_jobs(PROMOTION_PIPELINE_ID, f"refs/pull/{record['pr']}/merge")
                if ado and PROMOTION_PIPELINE_ID else [])
        _enrich_runs(ado, runs)
        record = dict(record, mainStatus=main_status, promotionAttempts=load_state(store).promotionAttempts)
        if not record.get("promotion"):
            record["promotion"] = {"pr": record["pr"], "attempts": record["promotionAttempts"],
                                   "lkgSha": record.get("lkgSha", "")}
        deferred = record.get("deferred", [])
        due = [a for a in deferred if a.get("notBefore", "") <= utc_iso(now)]
        candidate_runs = [r for r in runs if pr_view["mergeCommitSha"] and r.get("sourceVersion") == pr_view["mergeCommitSha"]]
        if due and candidate_runs:
            store.update("promotions", key, lambda v: dict(v, deferred=[a for a in deferred if a not in due]))
            latest = max(candidate_runs, key=lambda r: r.get("id", 0))
            executor.run([dict(a, buildId=latest["id"], notBefore="", candidate=pr_view["mergeCommitSha"]) for a in due])
            record = store.get("promotions", key).value
        executor.run(monitor.monitor_step(pr_view, runs, record, now))
        store.update("promotions", key, lambda v: dict(v, lastCheckedAt=utc_iso(now)))
    return 0


def _commit_parents(github, sha):
    """Parents of a commit from the GitHub API, or None when it can't be read (the caller alerts instead)."""
    from . import clients

    if not sha:
        return None
    try:
        parents = (github.get_commit(sha) or {}).get("parents")
    except (clients.ClientError, OSError, ValueError, AttributeError):
        return None
    return parents if isinstance(parents, list) else None


def _unresolved_threads(github, number):
    """Unresolved review threads on a PR, or None when they can't be read (the monitor then does not merge)."""
    from . import clients

    try:
        count = github.unresolved_review_threads(number)
    except (clients.ClientError, OSError, ValueError, AttributeError, TypeError) as error:
        print(f"##vso[task.logissue type=warning]promotion PR #{number}: review threads unreadable ({str(error)[:200]})")
        return None
    return count if isinstance(count, int) and not isinstance(count, bool) else None


def _refresh_promotion(store, executor, key, record, pr, now, dry_run):
    """Merge the current main into a promotion branch GitHub reports conflicting (a fast-forward push, never a force
    push), recorded as an automatic amendment: earlier approvals and runs stop counting. On a real conflict the
    pipeline owners are told and refreshing stops for the PR. Returns True when the branch moved."""
    from . import promotion

    number, branch, head = record["pr"], record.get("branch") or key, pr["head"]["sha"]
    if head != record.get("expectedHeadSha", head):
        return False  # monitor_step stops on the unexpected head
    try:
        if _git("rev-parse", "--is-shallow-repository").strip() == "true":
            # The monitor's checkout is shallow; the merge needs the merge bases.
            _git("fetch", "--quiet", "--unshallow", "origin", MAIN_BRANCH)
        _git("fetch", "--quiet", "origin", MAIN_BRANCH, f"+refs/heads/{branch}:refs/remotes/origin/{branch}")
        main_head = _git("rev-parse", f"origin/{MAIN_BRANCH}").strip()
    except (subprocess.CalledProcessError, OSError) as error:
        print(f"##vso[task.logissue type=warning]promotion PR #{number}: cannot fetch to refresh with "
              f"{MAIN_BRANCH} ({str(error)[:200]})")
        return False
    if _is_ancestor(main_head, head):
        return False
    status, tree, conflicts = _merge_tree(head, main_head)
    if status == "unavailable":
        print(f"##vso[task.logissue type=warning]promotion PR #{number}: cannot refresh with {MAIN_BRANCH} "
              f"({conflicts[0]})")
        return False
    if status == "conflict":
        files = "\n".join(f"- `{f}`" for f in conflicts)
        executor.run([{"type": "notify", "pr": number, "recipients": ["pipeline-owner"], "severity": "high",
                       "reason": "promotion-refresh-conflict", "title": "Promotion PR conflicts with main",
                       "body": f"Promotion PR #{number} conflicts with {MAIN_BRANCH} ({main_head[:12]}) and merging "
                               f"{MAIN_BRANCH} into `{branch}` conflicts in:\n{files}\n\nThe monitor stopped "
                               f"refreshing this PR. Merge {MAIN_BRANCH} into `{branch}`, resolve and push (never "
                               "force-push), then comment `/promotion amend <reason>` on the PR."}])
        if not dry_run:
            store.update("promotions", key, lambda v: dict(v, refreshStopped=True, conflictsWithMain=conflicts))
        return False
    title = f"Merge {MAIN_BRANCH} into {branch}"
    new = _git("commit-tree", tree, "-p", head, "-p", main_head, "-m", title).strip()
    if dry_run:
        print(f"[dry-run] refresh promotion PR #{number}: push {new} to refs/heads/{branch}")
        return False
    _git("push", "origin", f"{new}:refs/heads/{branch}")
    updated = store.update("promotions", key, lambda v: promotion.refresh(v, head, new, title, now)[0])
    try:
        executor.github.update_pr_body(number, promotion.with_amendments(pr.get("body"), updated.get("amendments")))
    except Exception as error:  # the status comment still lists the amendments
        print(f"##vso[task.logissue type=warning]promotion PR #{number}: could not update the description: "
              f"{str(error)[:200]}")
    print(f"promotion PR #{number} refreshed with {MAIN_BRANCH}: {head} -> {new}")
    return True


def _enrich_runs(ado, runs):
    """Attach failed test names and infra flags to failed jobs so promotion failures classify correctly."""
    from . import classifier

    patterns = [re.compile(p, re.IGNORECASE) for p in classifier.DEFAULT_INFRA_SIGNATURES]
    for run in runs:
        if str(run.get("result", "")).lower() not in ("failed", "partiallysucceeded", "canceled"):
            continue
        failed_tests = []
        if ado is not None:
            failed_tests = sorted({r.get("testCaseTitle") or r.get("automatedTestName", "")
                                   for r in (ado.get_test_results(run["id"]) or [])} - {""})
        for job in run.get("jobs", []):
            if str(job.get("result", "")).lower() not in ("failed", "canceled"):
                continue
            messages = " ".join(job.get("issues", []))
            job["infra"] = any(p.search(messages) for p in patterns) or str(job.get("result")).lower() == "canceled"
            if "build" not in job.get("name", "").lower():
                job["failedTests"] = failed_tests


def _main_status(ado):
    """Health of main from the latest completed run of the main CI pipeline (default WinUI-Nightly)."""
    if ado is None:
        return {"failingTests": [], "green": True}
    if not os.environ.get("MAIN_STATUS_PIPELINE_ID", "").isdigit():
        return {"failingTests": [], "green": True}
    definition = int(os.environ["MAIN_STATUS_PIPELINE_ID"])
    builds = [b for b in ado.list_builds(definition, MAIN_BRANCH, 5) if b.get("status") == "completed"]
    if not builds:
        return {"failingTests": [], "green": True}
    latest = builds[0]
    failing = sorted({r.get("testCaseTitle") or r.get("automatedTestName", "")
                      for r in (ado.get_test_results(latest["id"]) or [])} - {""})
    return {"failingTests": failing, "green": latest.get("result") == "succeeded", "buildId": latest["id"]}


def review_request(policy, role, pr, head, target, run_root, repo="microsoft/microsoft-ui-xaml"):
    """Cortex winui-pr-review launch request and pre-approval for one staging review run (WI-22/23/25a)."""
    cortex = policy["review"]["cortex"]
    seats = [{"id": f"{r.split('_')[-1].replace('-', '')}{i}", "role": r, "model": m}
             for r in cortex["roles"] for i, m in enumerate(cortex["models"][role])]
    request = {"url": f"https://github.com/{repo}/pull/{pr}", "head": head, "target": target, "seats": seats,
               "active_seconds": cortex["activeSeconds"], "discussion_rounds": cortex["discussionRounds"],
               "turn_seconds": cortex["turnSeconds"], "run_root": str(Path(run_root) / role),
               "review_role": role, "expected_target_ref": STAGING_BRANCH}
    preapproval = {"kind": "cortex-pr-review-preapproval", "policy": "winui-staging-agentic-signoff",
                   "target": {"provider": "github", "repository": repo, "base_branch": STAGING_BRANCH,
                              "pr": int(pr), "head": head},
                   "roles": [role],
                   "approved_by": f"policy:.github/agent-staging/agent-review-policy.json#{config.policy_hash(policy)}",
                   "permissions": ["run-local-review"]}
    return request, preapproval


def cmd_review_prepare(args):
    request, preapproval = review_request(config.load_policy(), args.role, args.pr, args.head, args.target,
                                          args.run_root, args.repo)
    _write_json(args.request_out, request)
    _write_json(args.preapproval_out, preapproval)
    print(f"prepared {args.role} review for PR {args.pr} at {args.head[:10]}")
    return 0


def culprit_input(run: dict, area_owners=None) -> dict:
    """`rank-suspects` input from a stored ValidationRun."""
    from . import area_tests

    prs = []
    for commit in run.get("window", []):
        if commit.get("kind") == "sync" or not commit.get("pr"):
            continue
        prs.append({"pr": commit["pr"], "sha": commit["sha"], "title": commit.get("title", ""),
                    "files": commit.get("files", []), "tests": commit.get("tests", []),
                    "areas": area_tests.areas_for_files(commit.get("files", []), area_owners) if area_owners else []})
    return {"run": {"id": str(run["runId"]), "head": run["sha"], "lkg": run.get("lkgSha", "")},
            "build_errors": [{"file": e.get("file", ""), "line": e.get("line") or 0, "code": e.get("code", ""),
                              "message": e.get("message", "")} for e in run.get("buildErrors", [])],
            "failures": [{"test": f["test"], "area": "", "message": f.get("message") or f.get("signature", ""),
                          "stack": []} for f in run.get("failures", [])],
            "prs": prs}


def cmd_review_start(args):
    github, _, _ = _clients(args)
    for name in ("winui-agent-review/primary", "winui-agent-review/verifier"):
        if github and not args.dry_run:
            github.publish_result(args.head, name, status="in_progress", title="Agent review running",
                                    summary=f"Started at {utc_iso(now_utc())}")
        print(f"{name}: in_progress")
    return 0


def cmd_culprit_input(args):
    from .models import Incident

    store = _store(args)
    incident = Incident.from_dict(store.get("incidents", args.incident).value)
    run = store.get("runs", incident.runId)
    if run is None:
        print(f"run {incident.runId} for {incident.id} not found")
        return 1
    _write_json(args.out, culprit_input(run.value, config.load_area_owners()))
    return 0


def cmd_merge_gate(args):
    """Publish the agent-review placeholder and human sign-off statuses on a staging PR's head."""
    from . import clients, merge_gate

    github = clients.GitHub(os.environ.get("GITHUB_TOKEN", ""), args.repo, dry_run=args.dry_run)
    pr = github.get_pr(args.pr)
    if pr.get("base", {}).get("ref") != STAGING_BRANCH:
        print(f"PR {args.pr} does not target {STAGING_BRANCH}; nothing to do")
        return 0
    required = [l.strip() for l in os.environ.get("STAGING_REQUIRED_SIGNOFFS", "").split(",") if l.strip()]
    statuses = merge_gate.gate_statuses(config.load_policy(), pr, github.list_reviews(args.pr), required)
    for context, state, description in statuses:
        github.create_status(pr["head"]["sha"], context, state, description, args.url or None)
    _summary("### Staging merge gate\n\n" + "\n".join(f"- {c}: {s} ({d})" for c, s, d in statuses))
    return 0


HEALTH_CHECKS = ("teams", "store", "github")


def cmd_dashboard_publish(args):
    """Collect live status (GitHub, Azure DevOps, git) and render it into the Azure DevOps staging dashboard."""
    from urllib.parse import quote
    from . import dashboard_ado
    from .clients import _Http
    from .dashboard_live import LiveCollector

    project_url = args.ado_url or (os.environ.get("SYSTEM_COLLECTIONURI", "").rstrip("/") + "/"
                                   + quote(os.environ.get("SYSTEM_TEAMPROJECT", "")))
    github_token = os.environ.get("GATEKEEPER_TOKEN") or os.environ.get("GITHUB_TOKEN", "")
    ado_token = os.environ.get("SYSTEM_ACCESSTOKEN") or os.environ.get("ADO_TOKEN", "")
    if not (args.dashboard_id and project_url.strip("/") and github_token and ado_token):
        print("dashboard-publish needs --dashboard-id (STAGING_DASHBOARD_ID), the Azure DevOps project URL, a GitHub "
              "token (GATEKEEPER_TOKEN or GITHUB_TOKEN) and an Azure DevOps token (SYSTEM_ACCESSTOKEN or ADO_TOKEN)")
        return 2
    issue = int(args.tracking_issue) if str(args.tracking_issue).isdigit() else None
    # The recorded state (stall, freeze, kill switch) and the command audit need the state store; without it the
    # dashboard infers the state from the runs and labels it as inferred.
    store = _store(args) if (args.store or os.environ.get("AGENT_STAGING_STORE")) else None
    collector = LiveCollector(args.repo, project_url, lambda: github_token, lambda: ado_token, _git_dir(), issue,
                              store=store)
    snapshot = collector.collect()
    github = f"https://github.com/{args.repo}"
    try:  # collect() already reported a failing definition lookup; publish without the link
        validation_id = collector.definition("validation")
    except Exception:
        validation_id = None
    links = {"pipelines": f"{project_url}/_build?definitionScope=%5CAgentStaging",
             "validationRuns": f"{project_url}/_build?definitionId={validation_id}" if validation_id else "",
             "prs": f"{github}/pulls?q=is%3Apr+base%3A{quote(STAGING_BRANCH, safe='')}",
             "trackingIssue": f"{github}/issues/{issue}" if issue else "",
             "docs": f"{github}/tree/{STAGING_BRANCH}/docs/agent-staging", "github": github,
             "prSearch": f"{github}/pulls?q=" + quote(f"is:pr base:{STAGING_BRANCH}")}
    crons = dashboard_ado.read_crons(Path(__file__).resolve().parents[1])
    sections = dashboard_ado.render_sections(snapshot, links, crons)
    for error in snapshot["errors"]:
        print(f"##vso[task.logissue type=warning]dashboard source: {error}")
    if args.dry_run:
        if hasattr(sys.stdout, "reconfigure"):
            sys.stdout.reconfigure(encoding="utf-8")  # the sections use emoji; Windows consoles default to cp1252
        for name, text in sections.items():
            print(f"===== {name}\n{text}\n")
        return 0
    http = _Http({"Authorization": f"Bearer {ado_token}", "Accept": "application/json"})
    result = dashboard_ado.publish(http, project_url, args.dashboard_id, sections, args.dashboard_team)
    print(f"published {len(sections)} sections; status {snapshot['status']}; dashboard eTag {result.get('eTag')}")
    return 0


def cmd_health_check(args):
    """Post a test card to Teams and read/write the state store and GitHub; exit 1 if any selected check fails."""
    from . import notify

    checks = [c.strip() for c in args.checks.split(",") if c.strip()]
    unknown = [c for c in checks if c not in HEALTH_CHECKS]
    if unknown or not checks:
        print(f"unknown or no checks {unknown}; choose from {', '.join(HEALTH_CHECKS)}")
        return 2
    github, _, teams = _clients(args)
    at = utc_iso(now_utc())
    results = {}

    def run(name, fn):
        try:
            results[name] = (True, fn())
        except Exception as error:  # report every check, not just the first failure
            results[name] = (False, f"{type(error).__name__}: {error}"[:300])

    def check_teams():
        webhook = os.environ.get("TEAMS_WEBHOOK_URL", "").strip()
        if not webhook or webhook.startswith("<") or teams is None:
            raise RuntimeError("TEAMS_WEBHOOK_URL is not set")
        links = [{"title": "Pipeline run", "url": args.url}] if args.url else []
        card = notify.teams_card(notify.Notification(
            channel="teams", audience=[], severity="info", links=links, title="Agentic staging health check",
            body=f"Test notification from the staging pipelines at {at}. No action needed."))
        teams.post_card(card)
        return "test card posted"

    def check_store():
        store = _store(args)
        value = store.update("health", "last", lambda v: dict(v, at=at, runUrl=args.url or ""), default={})
        back = store.get("health", "last")
        if back is None or back.value.get("at") != value["at"]:
            raise RuntimeError("written value not read back")
        return "read/write ok"

    def check_github():
        if github is None:
            raise RuntimeError("no GitHub token")
        github.get_ref("heads/staging/agentic_signoff")
        return "staging branch readable"

    for name in checks:
        run(name, {"teams": check_teams, "store": check_store, "github": check_github}[name])
    lines = [f"- {name}: {'OK' if ok else 'FAILED'} ({detail})" for name, (ok, detail) in results.items()]
    _summary("### Agentic staging health check\n\n" + "\n".join(lines))
    return 0 if all(ok for ok, _ in results.values()) else 1


def cmd_rank_suspects(args):
    """Rank the incident's suspects; an incomplete ranking never blocks probing (probe-plan uses window order)."""
    from . import suspect_rank

    try:
        ranked = suspect_rank.rank(_read_json(args.input))
    except (suspect_rank.RankError, OSError, ValueError, KeyError, TypeError) as error:
        ranked = {"status": "incomplete", "reason": f"{type(error).__name__}: {error}"[:600], "ranked": []}
        print(f"##vso[task.logissue type=warning]suspect ranking incomplete: {ranked['reason']}")
    _write_json(args.out, ranked)
    print(json.dumps(ranked["ranked"][:10]))
    return 0


# Test reports name a test run in the WPF or Win32Explicit host `<host>.<TAEF name>`; TAEF selects it by the bare name.
HOST_TEST_PREFIXES = ("WPF.", "Win32Explicit.")


def taef_test_name(reported):
    for prefix in HOST_TEST_PREFIXES:
        if reported.startswith(prefix):
            return reported[len(prefix):]
    return reported


def _tests_not_run(run_value, tests_run_file):
    """Failing tests of the run that a probe did not run in the same host (reported names must match), from the
    `changeTestsRun` list in the probe's summary.json; all of them when that list is missing."""
    expected = sorted({f["test"] for f in (run_value or {}).get("failures", [])})
    try:
        ran = set(_read_json(tests_run_file).get("changeTestsRun") or []) if tests_run_file else set()
    except (OSError, ValueError, AttributeError):
        ran = set()
    return [t for t in expected if t not in ran]


def cmd_probe_plan(args):
    from . import culprit
    from .models import Incident

    store = _store(args)
    incident = Incident.from_dict(store.get("incidents", args.incident).value)
    run = store.get("runs", incident.runId)
    commits = [StagingCommit.from_dict(c) for c in (run.value.get("window", []) if run else [])]
    if args.ranked and Path(args.ranked).exists():
        ranked = _read_json(args.ranked)
        if ranked.get("status") == "ranked":
            order = [r["pr"] for r in ranked.get("ranked", [])]
            store.update("incidents", incident.id, lambda v: dict(v, suspects=order))
            incident.suspects = order
    results = store.get("probes", args.incident)
    results = results.value if results else {}
    by_pr = {c.pr: c for c in commits}
    lkg_sha = (run.value.get("lkgSha") if run else "") or ""
    per_test = _probe_tests(store, args.incident)
    known = culprit.pre_existing(per_test.get(lkg_sha))
    failing = sorted({f["test"] for f in (run.value.get("failures", []) if run else [])})
    # Tests already shown to fail the same way at the LKG are not probed again; the rest still are.
    failing = [t for t in failing if t not in known] or failing
    archs = sorted({f.get("arch") for f in (run.value.get("failures", []) if run else []) if f.get("arch")}) \
        or ["x64fre"]
    first = [n for n in culprit.probe_plan(commits, incident.suspects) if n in by_pr]
    next_sha = culprit.next_bisect(commits, results)
    if not failing:
        # A build or repository-check failure has no test to re-run; a probe can't reproduce it. Hand the incident to
        # a human explicitly (unconfirmed), as probe-record does when probes cannot confirm a culprit.
        plan = {"incident": incident.id, "probeFirst": first, "nextBisect": None, "results": results, "probes": [],
                "skipped": "the run has no failing tests (build or check failure); no probe can reproduce it, "
                           "so the ranked suspects need a human"}
        from . import incidents
        from .models import INCIDENT_UNCONFIRMED

        current = store.get("incidents", incident.id).value.get("state")
        if current == "open":
            incidents.transition(store, incident.id, "culprit-search", "probe-plan", "culprit search", now_utc())
            current = "culprit-search"
        if current == "culprit-search":
            incidents.transition(store, incident.id, INCIDENT_UNCONFIRMED, "probe-plan", plan["skipped"], now_utc())
        print(f"##vso[task.logissue type=warning]{incident.id}: {plan['skipped']}")
        _write_json(args.out, plan)
        print(json.dumps(plan, indent=2))
        return 0
    # Probe each top suspect and its parent: the culprit is confirmed only when it fails and its parent passes. The
    # LKG is the parent of the first window commit and must pass too. The top suspect's later commits (newest first)
    # come next: confirmation also needs them, since a later pass would move the latest pass -> fail transition.
    index = {c.sha: i for i, c in enumerate(commits)}
    # The LKG first: when it fails the same way, the failure is pre-existing (main or the environment) and no staging
    # PR is blamed; the window's bisect otherwise assumes it passes.
    targets = [lkg_sha] if lkg_sha and lkg_sha not in per_test and lkg_sha not in results else []
    for rank, n in enumerate(first[:3]):
        i = index[by_pr[n].sha]
        shas = [commits[i].sha] + ([commits[i - 1].sha] if i > 0 else [])
        if rank == 0:
            shas += culprit.unprobed_after(commits, results, i)
        for sha in shas:
            if sha not in results and sha not in targets:
                targets.append(sha)
    if next_sha and next_sha not in targets and next_sha not in results:
        targets.append(next_sha)
    plan = {"incident": incident.id, "probeFirst": first, "nextBisect": next_sha, "results": results,
            "lkgSha": lkg_sha, "preExisting": sorted(known),
            "probes": [{"sha": sha, "tests": culprit.probe_selectors(taef_test_name(t) for t in failing), "archs": archs,
                        "includeScenarioTests": any("InteractionTests" in t or "AppTests" in t for t in failing)}
                       for sha in targets]}
    _write_json(args.out, plan)
    print(json.dumps(plan, indent=2))
    return 0


def cmd_probe_record(args):
    from . import culprit, incidents
    from .models import (Incident, INCIDENT_CULPRIT_CONFIRMED, INCIDENT_CULPRIT_SEARCH, INCIDENT_REVERTING,
                         INCIDENT_UNCONFIRMED)

    store = _store(args)
    now = now_utc()
    incident = Incident.from_dict(store.get("incidents", args.incident).value)
    run = store.get("runs", incident.runId)
    expected = [f for f in ((run.value.get("failures") if run else None) or []) if f.get("test")]
    lkg_sha = (run.value.get("lkgSha") if run else "") or ""
    summary = None
    if args.tests_run:
        try:
            summary = _read_json(args.tests_run)
        except (OSError, ValueError):
            summary = None
    if args.result in ("pass", "fail") and expected and isinstance(summary, dict) and "legs" in summary:
        # Per test: the same failure (signature) as the run, a different failure, or a pass.
        outcomes = culprit.classify_probe(expected, summary)
        known = culprit.pre_existing(outcomes if args.sha == lkg_sha else _probe_tests(store, args.incident).get(lkg_sha))
        missing = sorted(t for t, o in outcomes.items() if o == culprit.NOT_RUN and t not in known)
        # A reproduced failure counts even when another test did not run (e.g. the host crashed); only a pass or a
        # different failure needs every failing test to have run.
        if args.sha != lkg_sha and missing and culprit.aggregate(outcomes, known) != culprit.FAIL:
            # A pass only counts when every failing test ran in the host it failed in.
            print(f"##vso[task.logissue type=error]the probe of {args.sha} did not run {', '.join(missing)} in the "
                  "host that failed; nothing recorded")
            return 1
        store.update("probe-tests", args.incident, lambda v: dict(v, **{args.sha: outcomes}), default={})
        if args.sha == lkg_sha:
            by_arch = culprit.classify_probe_by_arch(expected, summary)
            store.update("probe-arch", args.incident, lambda v: dict(v, **{args.sha: by_arch}), default={})
        _reaggregate_probes(store, args.incident, lkg_sha)
    else:
        if args.result == "pass":
            missing = _tests_not_run(run.value if run else None, args.tests_run)
            if missing:
                # A pass only counts when every failing test ran in the host it failed in: a selector that matched
                # nothing (or ran only in another host) next to a passing test would otherwise blame the wrong commit.
                print(f"##vso[task.logissue type=error]the probe of {args.sha} passed without running "
                      f"{', '.join(missing)} in the host that failed; nothing recorded")
                return 1
        store.update("probes", args.incident, lambda v: dict(v, **{args.sha: args.result}), default={})
    outcome = {}

    def decide(value):
        # Decided inside the incident's compare-and-set from the probe results read here: every recorder writes its
        # result before this point, so a slower recorder never publishes an older snapshot over a newer verdict.
        outcome.clear()
        if value.get("state") == INCIDENT_REVERTING or value.get("state") in incidents.TERMINAL:
            outcome["state"] = value.get("state")
            return value
        latest = store.get("probes", args.incident)
        results = latest.value if latest else {}
        # The window of the run the incident tracks now: a newer failing run may have attached since it was read.
        run = store.get("runs", value.get("runId"))
        commits = [StagingCommit.from_dict(c) for c in (run.value.get("window", []) if run else [])]
        failing = {f["test"] for f in ((run.value.get("failures") if run else None) or []) if f.get("test")}
        base = (run.value.get("lkgSha") if run else "") or ""
        known = culprit.pre_existing(_probe_tests(store, args.incident).get(base))
        if failing and failing <= known:
            verdict = {"status": "pre-existing", "culprits": [], "preExisting": sorted(known), "lkgSha": base}
            outcome.update(next=None, verdict=verdict)
            return incidents.apply_verdict(
                value, INCIDENT_UNCONFIRMED, [], "probe",
                f"every failing test fails the same way at the LKG {base[:12]}: pre-existing on main or in the test "
                "environment, not caused by a staging PR; quarantine or fix the tests, then unfreeze", now)
        next_sha = culprit.next_bisect(commits, results)
        # Every result re-evaluates the verdict until a revert starts: a later result can move the latest
        # pass -> fail transition, and an open search clears a verdict that is no longer supported.
        outcome["next"] = next_sha
        if next_sha is None:
            lkg_outcomes = _probe_tests(store, args.incident).get(base)
            if lkg_outcomes is not None:
                lkg_result = culprit.aggregate(lkg_outcomes, known)
            else:
                # No per-test outcomes: the LKG is unbuildable or has no result yet, so it is not a passing parent.
                # Only a run without an LKG, which has nothing to probe, keeps the implicit pass.
                lkg_result = results.get(base, culprit.NOT_RUN) if base else culprit.PASS
            verdict = culprit.confirm(results, commits, lkg_result)
            confirmed = verdict["status"] == "confirmed"
            state = INCIDENT_CULPRIT_CONFIRMED if confirmed else INCIDENT_UNCONFIRMED
            reason = "confirmed by probe" if confirmed else verdict["status"]
            if verdict.get("syncCulprit"):
                reason = f"sync merge {verdict['syncCulprit']} breaks; not revertible, needs a fix on main or staging"
        else:
            verdict = {"status": "searching", "culprits": [], "nextBisect": next_sha}
            state, reason = INCIDENT_CULPRIT_SEARCH, f"probing {next_sha}"
        outcome["verdict"] = verdict
        return incidents.apply_verdict(value, state, verdict["culprits"], "probe", reason, now)

    store.update("incidents", incident.id, decide)
    _apply_lkg_baseline(args, store, incident.id, now)
    if "state" in outcome:
        print(f"{incident.id} is {outcome['state']}; probe result recorded, verdict unchanged")
        return 0
    if outcome["next"]:
        print(f"{incident.id}: the search continues at {outcome['next']}; "
              "queue WinUI-Staging-Culprit again to probe it")
    print(json.dumps(outcome["verdict"], indent=2))
    return 0


def _apply_lkg_baseline(args, store, incident_id, now):
    """Act on the LKG probe of an incident's change-test failures:
    - failures reproduced with the same signature at the LKG become known LKG failures on its record, so later runs
      decide them at Finish without a probe;
    - when every failing test is pre-existing the incident is resolved and its provisional freeze lifted (no other
      open incident), and the run no longer counts as a consecutive failure;
    - when the LKG passes a failing test it is a regression: staging freezes if it is not frozen yet
      (failurePolicy.holdWhileBaselinePending false) and the culprit search and revert flow continue."""
    from . import baseline, culprit, incidents
    from .models import INCIDENT_RESOLVED, INCIDENT_REVERT_PENDING, INCIDENT_REVERTING

    value = store.get("incidents", incident_id)
    value = value.value if value else {}
    run = store.get("runs", value.get("runId", ""))
    run = run.value if run else {}
    lkg_sha = run.get("lkgSha") or ""
    outcomes = (store.get("probe-arch", incident_id) or None)
    outcomes = (outcomes.value if outcomes else {}).get(lkg_sha)
    if not lkg_sha or outcomes is None or not run.get("baselinePending"):
        return
    failures = [f for f in run.get("failures") or [] if f.get("test")]

    def outcome(f):
        return outcomes.get(f"{f['test']}@{f.get('arch', '')}")

    # Evidence: (test, arch, signature) triples the LKG reproduced. Merging is idempotent.
    reproduced = [baseline.entry(f, f"LKG probe for {incident_id}", utc_iso(now))
                  for f in failures if outcome(f) == culprit.FAIL]
    record = _lkg_record(store, lkg_sha)
    if reproduced and record:
        store.update("lkg", record["tag"], lambda v: dict(v, knownFailures=baseline.merge(v.get("knownFailures"),
                                                                                          reproduced)))
    verdict = ("pre-existing" if failures and len(reproduced) == len(failures)
               else "regression" if any(outcome(f) == culprit.PASS for f in failures) else "")
    if not verdict:
        return  # a different failure or a test the LKG did not run: the culprit search leaves it to a person
    claimed = {}

    def claim(v):
        # Decided once per incident (`baselineDecided`) and applied until `baselineApplied`: a retry after a failed
        # write finishes the remaining steps, which are idempotent. Never on an incident being reverted.
        if v.get("baselineApplied") or v.get("state") in {INCIDENT_REVERT_PENDING, INCIDENT_REVERTING}:
            return v
        if v.get("state") in incidents.TERMINAL and not v.get("baselineDecided"):
            return v
        claimed["verdict"] = v.get("baselineDecided") or verdict
        return v if v.get("baselineDecided") else dict(v, baselineDecided=verdict)

    store.update("incidents", incident_id, claim)
    if not claimed:
        return
    verdict, run_id, opened = claimed["verdict"], run.get("runId", ""), value.get("openedAt", "")
    note = None
    if verdict == "pre-existing":
        if (store.get("incidents", incident_id).value or {}).get("state") not in incidents.TERMINAL:
            incidents.transition(store, incident_id, INCIDENT_RESOLVED, "probe",
                                 "every failing change test fails the same way at the LKG: pre-existing", now)
        others = [k for k, s in store.list("incidents") if k != incident_id and _holds_freeze(store, s.value)]
        lifted = {}

        def lift(v):
            done = list(v.get("baselineLiftedRuns") or [])
            n = int(v.get("consecutiveFailures") or 0)
            if run_id not in done:
                n = max(0, n - (1 if v.get("lastRunId") == run_id else 0))
                done = (done + [run_id])[-20:]
            frozen, by = bool(v.get("frozen")), v.get("frozenBy") or ""
            # Only the automatic hold is lifted: an operator's /staging freeze and other incidents' freezes stay.
            if frozen and by == "baseline-hold" and not others:
                frozen, by = False, ""
                lifted["now"] = True
            return dict(v, consecutiveFailures=n, frozen=frozen, frozenBy=by, baselineLiftedRuns=done)

        state = store.update(STATE_TABLE, STATE_KEY, lift, default=PipelineState().to_dict())
        note = (f"{incident_id}: the failing change tests fail the same way at the LKG {lkg_sha[:12]} (pre-existing "
                "on main or in the test environment). No staging PR is blamed; "
                + ("staging is unfrozen." if lifted or not state.get("frozen") else
                   "staging stays frozen (another incident or an operator freeze)."))
    else:
        frozen = {}

        def freeze(v):
            # Never over an operator's /staging unfreeze made after this incident opened.
            if v.get("frozen") or (v.get("operatorUnfrozenAt") and opened and v["operatorUnfrozenAt"] >= opened):
                return v
            frozen["now"] = True
            return dict(v, frozen=True, frozenBy="controller")

        store.update(STATE_TABLE, STATE_KEY, freeze, default=PipelineState().to_dict())
        note = (f"{incident_id}: a failing change test passes at the LKG {lkg_sha[:12]}: a staging regression. "
                + ("Staging is frozen; " if frozen else "")
                + "the culprit search and revert flow continue.")
    store.update("incidents", incident_id, lambda v: dict(v, baselineApplied=True))
    if note:
        print(note)
        try:
            _executor(args, store, now=now).run([{"type": "notify", "channel": "teams", "incident": incident_id,
                                                  "title": "Staging LKG baseline", "body": note,
                                                  "stage": "baseline"}])
        except Exception as error:  # the state is recorded; the monitor syncs STAGING_FROZEN
            print(f"##vso[task.logissue type=warning]baseline notification not sent: {str(error)[:200]}")


def _holds_freeze(store, value):
    """Whether an open incident keeps staging frozen: a product failure (not infra), not decided pre-existing, and not
    a baseline still pending under a policy that does not hold intake for it."""
    from . import incidents

    if value.get("state") in incidents.TERMINAL or value.get("kind") == incidents.KIND_INFRA:
        return False
    decided = value.get("baselineDecided")
    if decided == "pre-existing":
        return False
    run = store.get("runs", value.get("runId", ""))
    pending = bool(run and run.value.get("baselinePending"))
    hold = (config.load_owners().get("failurePolicy") or {}).get("holdWhileBaselinePending", True)
    return not (pending and not hold and decided != "regression")


def _probe_tests(store, incident_id):
    """{sha: {test: outcome}} recorded by probe-record for an incident."""
    stored = store.get("probe-tests", incident_id)
    return dict(stored.value) if stored else {}


def _reaggregate_probes(store, incident_id, lkg_sha):
    """Rewrite every probed commit's result from its per-test outcomes without the pre-existing tests (those failing
    the same way at the LKG), which may have changed with this result. Results recorded without per-test outcomes
    (unbuildable) are kept."""
    from . import culprit

    per_test = _probe_tests(store, incident_id)
    known = culprit.pre_existing(per_test.get(lkg_sha))
    fresh = {sha: culprit.aggregate(o, known) for sha, o in per_test.items() if sha != lkg_sha}

    def merge(value):
        kept = {k: v for k, v in value.items() if k not in per_test}
        return dict(kept, **{k: v for k, v in fresh.items() if v is not None})

    store.update("probes", incident_id, merge, default={})


def cmd_review_decide(args):
    from . import review
    from datetime import datetime as _dt

    policy = config.load_policy()
    phash = config.policy_hash(policy)
    primary = review.normalize_review(_read_json(args.primary), "primary", args.head, args.base, phash)
    verifier = (review.normalize_review(_read_json(args.verifier), "verifier", args.head, args.base, phash)
                if args.verifier and Path(args.verifier).exists() else None)
    started = _dt.strptime(args.started_at, "%Y-%m-%dT%H:%M:%SZ").replace(tzinfo=timezone.utc) \
        if args.started_at else now_utc()
    checks = review.decide(primary, verifier, policy, now_utc(), started)
    github, _, _ = _clients(args)
    for check in checks:
        _summary(f"### {check.name}: {check.conclusion}\n\n{check.title}\n\n{check.summary}")
        if github and not args.dry_run:
            if check.conclusion == "pending":
                github.publish_result(args.head, check.name, status="in_progress", title=check.title,
                                        summary=check.summary)
            else:
                github.publish_result(args.head, check.name, conclusion=check.conclusion, title=check.title,
                                        summary=check.summary)
    return 0


def cmd_command(args):
    from . import audit, commands
    from .models import AuditEntry

    store = _store(args)
    cmd = commands.parse_command(args.text)
    if cmd is None:
        print("no command")
        return 0
    owners = config.load_owners()
    executor = _executor(args, store, owners)
    teams = {}
    for role_team in {v for v in owners.get("roles", {}).values() if str(v).startswith("@")}:
        org, slug = role_team[1:].split("/", 1)
        teams[role_team] = ({m["login"].lower() if isinstance(m, dict) else str(m).lower()
                             for m in executor.github.list_team_members(org, slug)} if executor.github else set())
    allowed, reason = commands.authorize(cmd, args.actor, teams, owners)
    if not allowed:
        audit.record(store, AuditEntry(at=utc_iso(now_utc()), actor=args.actor, action=cmd.name, reason=reason,
                                       source=args.source, result="denied"))
        print(f"denied: {reason}")
        return 1
    entry = commands.apply_command(cmd, args.actor, store, now_utc())
    if args.pr and entry.details.get("requestKey"):
        store.update("requests", entry.details["requestKey"], lambda v: dict(v, pr=args.pr))
    print(json.dumps(entry.to_dict(), indent=2))
    state = load_state(store)
    executor.run([{"type": "set-variable", "name": "STAGING_INTAKE_ENABLED", "value": "false" if state.killSwitch else "true"},
                  {"type": "set-variable", "name": "STAGING_FROZEN", "value": "true" if state.frozen else "false"}])
    return 0


def _revert_branch(incident_id, shas, title, body, args, executor):
    """Create revert/<incident> from staging head with `git revert` of each sha (newest first) and open a PR."""
    branch = f"revert/{incident_id}"
    _git("fetch", "--quiet", "origin", STAGING_BRANCH)
    _git("checkout", "--quiet", "-B", branch, f"origin/{STAGING_BRANCH}")
    for sha in shas:
        parents = _git("show", "-s", "--format=%P", sha).split()
        extra = ["-m", "1"] if len(parents) > 1 else []
        _git("revert", "--no-edit", *extra, sha)
    if args.dry_run:
        print(f"[dry-run] would push {branch} and open revert PR: {title}")
        return None
    _git("push", "--force", "origin", f"HEAD:refs/heads/{branch}")
    pr = executor.github.create_pr(title=title, head=branch, base=STAGING_BRANCH, body=body)
    executor.github.add_labels(pr["number"], ["revert", "staging-fix", "agent-authored"])
    validation = os.environ.get("STAGING_VALIDATION_PIPELINE_ID", "")
    if validation.isdigit() and executor.ado:
        executor.ado.queue_build(int(validation), branch, {"mode": "verify-branch"})
    return pr


def cmd_revert_execute(args):
    from . import incidents, revert
    from .models import Incident, INCIDENT_REVERTING

    store = _store(args)
    now = now_utc()
    executor = _executor(args, store, now=now)
    incident = Incident.from_dict(store.get("incidents", args.incident).value)
    run = store.get("runs", incident.runId)
    commits = [StagingCommit.from_dict(c) for c in (run.value.get("window", []) if run else [])]
    if args.rollback:
        plan = revert.plan_rollback(commits, run.value.get("lkgSha", "") if run else "")
    else:
        if not incident.culprits:
            print(f"{incident.id} has no confirmed culprit; use --rollback or confirm a culprit first")
            return 1
        plan = revert.plan_revert(commits, set(incident.culprits))
    if incident.revertPlan.get("revertPr"):
        print(f"{incident.id} already has revert PR #{incident.revertPlan['revertPr']}")
        return 0
    shas = plan.get("shas", []) + plan.get("mergeReverts", [])
    body = (f"Automated revert for staging incident {incident.id}.\n\nReverted PRs (newest first): "
            + ", ".join(f"#{n}" for n in plan.get("revert", [])) + f"\n\nReason: {plan.get('reason', '')}\n\n"
            "The revert tree is built and BVT-validated (`mode=verify-branch`) before the Gatekeeper merges it.")
    planned = sorted(incident.culprits)

    def same_verdict(value):
        # A late probe result can change the verdict between reading it and starting the revert, and another worker
        # may already have moved the incident to reverting with a newer verdict.
        current = sorted(value.get("culprits") or [])
        if args.rollback or current == planned:
            return None
        return f"the culprits changed from {planned} to {current} after the revert was planned; approve again"

    try:
        incidents.transition(store, incident.id, INCIDENT_REVERTING, args.actor, "revert approved", now,
                             guard=same_verdict)
    except ValueError as error:
        print(f"##vso[task.logissue type=error]{error}")
        return 1
    pr = _revert_branch(incident.id, shas, plan.get("title") or f"Revert staging incident {incident.id}", body,
                        args, executor)
    if pr is not None:
        store.update("incidents", incident.id, lambda v: dict(v, revertPlan=dict(plan, revertPr=pr["number"])))
        for number in plan.get("revert", []):
            executor.run([{"type": "notify", "pr": number, "channel": "pr-comment",
                           "body": f"This PR is being reverted from `{STAGING_BRANCH}` by #{pr['number']} "
                                   f"(incident {incident.id}). Re-land it as a new PR with the fix."}])
    return 0


COMMENT_CURSOR = "commentCursor"


def poll_comment_commands(store, github, repo, now):
    """Slash commands from PR/issue comments: read new comments since the last poll and record each one through
    the comment command handler. Returns the number of comments handled."""
    from datetime import timedelta
    from . import dashboard_api

    stored = store.get("state", COMMENT_CURSOR)
    start = utc_iso(now - timedelta(minutes=15))
    cursor = stored.value if stored else {"since": start, "createdFloor": start}
    floor = cursor.get("createdFloor", cursor["since"])
    owners = config.load_owners()
    teams = {}
    for team in {v for v in owners.get("roles", {}).values() if str(v).startswith("@")}:
        org, slug = team[1:].split("/", 1)
        teams[team] = {m["login"].lower() if isinstance(m, dict) else str(m).lower()
                       for m in github.list_team_members(org, slug)}
    handled = 0
    for comment in github.list_issue_comments_since(cursor["since"]):
        updated = comment.get("updated_at") or comment.get("created_at") or cursor["since"]
        if (comment.get("created_at") or "") < floor:
            # Edits to comments created before polling started never run commands.
            _advance_cursor(store, updated, floor)
            continue
        number = int(str(comment.get("issue_url", "")).rstrip("/").rsplit("/", 1)[-1] or 0)
        issue = {"number": number}
        if "/pull/" in comment.get("html_url", ""):
            issue["pull_request"] = {"url": comment["html_url"]}
        payload = {"action": "created", "repository": {"full_name": repo}, "comment": comment, "issue": issue}
        code, result = dashboard_api.handle_webhook(store, "issue_comment", payload, teams, owners, now, repo=repo)
        if code == 200:
            handled += 1
            print(f"comment {comment['id']} on #{number}: {result.get('denied') or result.get('audit', {}).get('action')}")
        _advance_cursor(store, updated, floor)
    return handled


def _advance_cursor(store, updated_at, floor):
    """Persist after each comment so a failure mid-batch never replays earlier ones (they're also id-deduplicated)."""
    store.update("state", COMMENT_CURSOR,
                 lambda v: {"since": max(v.get("since", updated_at), updated_at), "createdFloor": floor},
                 default={"since": updated_at, "createdFloor": floor})


def _amend_promotion(store, github, request, now, dry_run):
    """`/promotion amend <reason>`: accept the commits pushed to the open promotion PR (promotion.amend) and resume
    monitoring on the new head. Returns the request result."""
    from . import audit, promotion
    from .models import AuditEntry

    number = request.get("pr")
    if not number:
        return "failed: /promotion amend must be issued as a comment on the open promotion PR"
    key, record = next(((k, s.value) for k, s in store.list("promotions")
                        if s.value.get("pr") == number and s.value.get("state") in ("open", "stopped")), (None, None))
    if record is None:
        return f"failed: #{number} is not an open promotion PR"
    if github is None:
        return "skipped: no GitHub client"
    pr = github.get_pr(number)
    lkg_sha = record.get("lkgSha") or record.get("expectedHeadSha", "")
    head_sha = (pr.get("head") or {}).get("sha", "")
    comparison = github.compare(lkg_sha, head_sha) if lkg_sha else {}
    accepted = record.get("expectedHeadSha", "")
    since = (github.compare(accepted, head_sha)
             if accepted and accepted not in (lkg_sha, head_sha) and head_sha else None)
    actor, reason = request.get("actor", ""), request.get("reason", "")
    try:
        promotion.amend(record, pr, comparison, actor, reason, now, since)
    except ValueError as error:
        return f"failed: {error}"
    updated = store.update("promotions", key,
                           lambda v: promotion.amend(v, pr, comparison, actor, reason, now, since)[0])
    amendment = updated["amendments"][-1]
    audit.record(store, AuditEntry(at=utc_iso(now), actor=actor, action="promotion.amend", target=f"#{number}",
                                   reason=reason, source="process-requests",
                                   details={"fromSha": amendment["fromSha"], "toSha": amendment["toSha"],
                                            "commits": [c["sha"] for c in amendment["commits"]]}))
    if not dry_run:
        try:
            github.update_pr_body(number, promotion.with_amendments(pr.get("body"), updated.get("amendments")))
        except Exception as error:  # the status comment still lists the amendments
            print(f"##vso[task.logissue type=warning]promotion PR #{number}: could not update the description: "
                  f"{str(error)[:200]}")
    print(f"promotion PR #{number} amended: {amendment['fromSha']} -> {amendment['toSha']} "
          f"({len(amendment['commits'])} commit(s))")
    return "done"


def cmd_process_requests(args):
    """Executes pending operator requests recorded by slash commands."""
    from . import lkg
    from .models import LkgRecord

    store = _store(args)
    now = now_utc()
    executor = _executor(args, store, now=now)
    if executor.github is not None:
        # Comments are always polled: no webhook receiver is hosted, with or without the Gatekeeper App.
        poll_comment_commands(store, executor.github, args.repo, now)
    handled = 0
    for key, stored in store.list("requests"):
        request = stored.value
        if request.get("status") != "pending":
            continue
        name, rargs, result = request["command"], request.get("args", []), "done"
        try:
            if name == "approve-revert":
                sub = argparse.Namespace(**vars(args), incident=rargs[0], rollback=False, actor=request["actor"])
                result = "done" if cmd_revert_execute(sub) == 0 else "failed"
            elif name == "staging.rollback":
                open_ids = [k for k, s in store.list("incidents") if s.value.get("state") not in ("resolved", "superseded")]
                if not open_ids:
                    result = "failed: no open incident to roll back"
                else:
                    sub = argparse.Namespace(**vars(args), incident=open_ids[-1], rollback=True, actor=request["actor"])
                    result = "done" if cmd_revert_execute(sub) == 0 else "failed"
            elif name in ("staging.run-now", "staging.sync", "promotion.promote"):
                var = {"staging.run-now": "STAGING_VALIDATION_PIPELINE_ID", "staging.sync": "STAGING_SYNC_PIPELINE_ID",
                       "promotion.promote": "STAGING_PROMOTION_PIPELINE_ID"}[name]
                definition = os.environ.get(var, "")
                # Only WinUI-Staging-Validation declares `force`; Azure rejects undeclared template parameters, and
                # promotion-cut applies its own eligibility (a re-cut requested by /eject or /reject is allowed).
                params = {"force": "true"} if name == "staging.run-now" else {}
                if definition.isdigit() and executor.ado and not args.dry_run:
                    executor.ado.queue_build(int(definition), STAGING_BRANCH if name != "staging.sync" else MAIN_BRANCH, params)
                else:
                    result = f"skipped: {var} not configured" if not definition.isdigit() else "dry-run"
            elif name == "lkg.invalidate":
                tag = rargs[0]
                stored_lkg = store.get("lkg", tag)
                if stored_lkg is None:
                    result = f"failed: unknown LKG {tag}"
                else:
                    record = lkg.invalidate(LkgRecord.from_dict(stored_lkg.value), request.get("reason", ""))
                    store.update("lkg", tag, lambda _: record.to_dict())
                    latest = lkg.latest_promotable([LkgRecord.from_dict(s.value) for _, s in store.list("lkg")])
                    store.update(STATE_TABLE, STATE_KEY, lambda v: dict(v, lkgSha=latest.sha if latest else "",
                                                                         lkgTag=latest.tag if latest else ""),
                                 default=PipelineState().to_dict())
                    if latest and executor.github and not args.dry_run:
                        executor.github.update_ref(f"tags/{LKG_POINTER_TAG}", latest.sha, force=True)
            elif name in ("eject", "reject"):
                promo_key, promo = next(((k, s.value) for k, s in store.list("promotions")
                                         if s.value.get("state") in ("open", "stopped")), (None, None))
                ejected = int(str(rargs[0]).lstrip("#")) if name == "eject" else None
                batch = {p.get("pr") for p in ((promo or {}).get("manifest") or {}).get("prs", [])}
                if promo is None:
                    result = "failed: no open promotion PR"
                elif name == "eject" and ejected not in batch:
                    result = f"failed: #{ejected} is not in promotion PR #{promo['pr']}"
                else:
                    actions = [{"type": "close-pr", "pr": promo["pr"], "reason": f"{name}: {request.get('reason', '')}"},
                               {"type": "recut-promotion", "manifestDeltaFrom": promo["pr"]}]
                    if name == "eject":
                        # Every LKG from the first one containing the PR also contains it, including LKGs older
                        # than the promoted one; the re-cut must start below them.
                        first = next((r for r in sorted((LkgRecord.from_dict(s.value) for _, s in store.list("lkg")),
                                                        key=lambda r: r.createdAt) if ejected in r.prs), None)
                        actions.insert(1, {"type": "mark-lkgs-not-promotable", "pr": promo["pr"],
                                           "fromLkgSha": first.sha if first else promo.get("lkgSha"),
                                           "reason": f"contains #{ejected}, ejected from promotion PR #{promo['pr']}"})
                        store.update("promotions", promo_key,
                                     lambda v: dict(v, ejectedPrs=sorted(set(v.get("ejectedPrs", [])) | {ejected})))
                    executor.run(actions)
            elif name == "promotion.amend":
                result = _amend_promotion(store, executor.github, request, now, args.dry_run)
            elif name in ("agent-review.override", "agent-review.resolve"):
                pr_number = request.get("pr")
                if not pr_number:
                    result = "failed: command must be issued on a PR"
                elif executor.github and not args.dry_run:
                    head = executor.github.get_pr(pr_number)["head"]["sha"]
                    checks = (["winui-agent-review/primary", "winui-agent-review/verifier"] if not rargs or
                              name == "agent-review.resolve" else [f"winui-agent-review/{rargs[0]}"])
                    if name == "agent-review.resolve" and rargs and rargs[0] == "confirm":
                        conclusion, title = "failure", f"Dispute resolved by @{request['actor']}: blocker confirmed"
                    else:
                        conclusion, title = "success", f"Overridden by @{request['actor']}"
                    for check in checks:
                        executor.github.publish_result(head, check, conclusion=conclusion, title=title,
                                                         summary=request.get("reason", ""))
            else:
                result = f"skipped: no processor for {name}"
        except Exception as error:  # record and continue with the next request
            result = f"failed: {error}"
        store.update("requests", key, lambda v, r=result: dict(v, status=r if r != "done" else "done",
                                                                processedAt=utc_iso(now)))
        print(f"{name} {rargs}: {result}")
        handled += 1
    state = load_state(store)
    executor.run([{"type": "set-variable", "name": "STAGING_INTAKE_ENABLED", "value": "false" if state.killSwitch else "true"},
                  {"type": "set-variable", "name": "STAGING_FROZEN", "value": "true" if state.frozen else "false"}])
    print(f"processed {handled} request(s)")
    return 0


def cmd_merge_queue(args):
    """Dependency-ordered squash merges of green agent PRs into staging (WI-21)."""
    from . import merge_queue

    store = _store(args)
    now = now_utc()
    executor = _executor(args, store, now=now)
    github = executor.github
    if github is None:
        print("merge-queue needs GATEKEEPER_TOKEN")
        return 1
    prs, merged, closed = [], set(), set()
    for item in github.list_open_prs(STAGING_BRANCH):
        detail = github.get_pr(item["number"])
        prs.append({"number": item["number"], "labels": [l["name"] for l in item.get("labels", [])],
                    "body": item.get("body") or "", "headSha": item["head"]["sha"],
                    "headRef": item["head"].get("ref", ""), "draft": item.get("draft", False),
                    "baseRef": item["base"]["ref"], "mergeableState": detail.get("mergeable_state", ""),
                    "checks": github.list_check_conclusions(item["head"]["sha"])})
    for dep in sorted({d for p in prs for d in merge_queue.depends_on(p["body"])}):
        info = github.get_pr(dep)
        if info.get("merged"):
            merged.add(dep)
        elif info.get("state") == "closed":
            closed.add(dep)
    merged_today = len(store.list("merges", now.strftime("%Y-%m-%d")))
    actions, decisions = merge_queue.plan_merges(prs, load_state(store), config.load_policy(), merged, closed,
                                                 merged_today)
    for number, reason in decisions:
        print(f"#{number}: {reason}")
    executor.run(actions)
    return 0


def cmd_bvt_admission(args):
    from . import bvt_admission

    stats = _read_json(args.stats)
    frozen = set(_read_json(args.frozen)) if args.frozen else set()
    result = bvt_admission.evaluate(stats, frozen, now_utc())
    _write_json(args.out, result)
    print(json.dumps({k: len(v) for k, v in result.items() if isinstance(v, list)}))
    return 0


def cmd_bvt_quarantine(args):
    """Remove flaky tests from the BVT (manifest only) or bring them back. Edits test/bvt/bvt-manifest.json."""
    from . import bvt_admission

    path = config.REPO_ROOT / config.BVT_MANIFEST_PATH
    manifest = json.loads(path.read_text(encoding="utf-8"))
    if args.release:
        manifest, changed = bvt_admission.release(manifest, args.test)
    else:
        names = list(args.test)
        if args.from_admission:
            names += [d["test"] if isinstance(d, dict) else d for d in _read_json(args.from_admission).get("demote", [])]
        manifest, changed = bvt_admission.quarantine(manifest, names, args.reason or "flaky (BVT admission)",
                                                     now_utc().strftime("%Y-%m-%d"))
    path.write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    print(("released: " if args.release else "quarantined: ") + (", ".join(changed) or "none"))
    print(f"BVT query: {bvt_admission.bvt_query(manifest)}")
    return 0


def cmd_audit_export(args):
    from . import audit
    from .models import parse_iso

    rows = audit.export(_store(args), parse_iso(args.since), parse_iso(args.until))
    _write_json(args.out, rows)
    print(f"{len(rows)} audit entries")
    return 0


def cmd_store_copy(args):
    from .store import copy_store

    tables = [t.strip() for t in args.tables.split(",") if t.strip()] or None
    counts = copy_store(_open_store(args.source), _open_store(args.to), tables=tables, dry_run=args.dry_run)
    prefix = "dry run: would copy" if args.dry_run else "copied"
    print(f"{prefix} {counts['created']} new and {counts['replaced']} changed records; {counts['unchanged']} already equal")
    return 0


def build_parser():
    parser = argparse.ArgumentParser(prog="agentstaging", description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--store", default=None,
                        help="file:<dir>, adogit://dev.azure.com/<organization>/<project>/<repository>/refs/heads/"
                             "<branch> or azuretable:<account>/<table>")
    parser.add_argument("--repo", default=os.environ.get("GITHUB_REPOSITORY", "microsoft/microsoft-ui-xaml"))
    parser.add_argument("--dry-run", action="store_true")
    sub = parser.add_subparsers(dest="command", required=True)

    p = sub.add_parser("intake"); p.add_argument("--event", required=True); p.set_defaults(func=cmd_intake)
    p = sub.add_parser("validation-plan"); p.add_argument("--head", required=True); p.add_argument("--out", required=True)
    p.add_argument("--force", action="store_true")
    p.add_argument("--run-id", default=os.environ.get("BUILD_BUILDID", ""), help="takes the validation lock")
    p.set_defaults(func=cmd_validation_plan)
    p = sub.add_parser("validation-finish"); p.add_argument("--plan", required=True)
    p.add_argument("--results", required=True); p.add_argument("--run-id", required=True)
    p.add_argument("--url", default=""); p.add_argument("--out", default="run.json")
    p.set_defaults(func=cmd_validation_finish)
    p = sub.add_parser("lkg"); p.add_argument("action", choices=["latest"]); p.add_argument("--out")
    p.set_defaults(func=cmd_lkg)
    p = sub.add_parser("sync-main"); p.set_defaults(func=cmd_sync_main)
    p = sub.add_parser("promotion-cut"); p.set_defaults(func=cmd_promotion_cut)
    p = sub.add_parser("promotion-monitor"); p.set_defaults(func=cmd_promotion_monitor)
    p = sub.add_parser("probe-plan"); p.add_argument("--incident", required=True); p.add_argument("--out", required=True)
    p.add_argument("--ranked", help="rank-suspects output (ranked.json)")
    p.set_defaults(func=cmd_probe_plan)
    p = sub.add_parser("probe-record"); p.add_argument("--incident", required=True); p.add_argument("--sha", required=True)
    p.add_argument("--result", required=True, choices=["pass", "fail", "unbuildable"])
    p.add_argument("--tests-run", default="", help="the probe's summary.json (changeTestsRun); required for a pass")
    p.set_defaults(func=cmd_probe_record)
    p = sub.add_parser("review-decide"); p.add_argument("--primary", required=True); p.add_argument("--verifier")
    p.add_argument("--head", required=True); p.add_argument("--base", required=True); p.add_argument("--started-at")
    p.set_defaults(func=cmd_review_decide)
    p = sub.add_parser("command"); p.add_argument("--text", required=True); p.add_argument("--actor", required=True)
    p.add_argument("--source", default="github-comment"); p.add_argument("--pr", type=int)
    p.set_defaults(func=cmd_command)
    p = sub.add_parser("revert-execute"); p.add_argument("--incident", required=True)
    p.add_argument("--rollback", action="store_true"); p.add_argument("--actor", default="gatekeeper")
    p.set_defaults(func=cmd_revert_execute)
    p = sub.add_parser("process-requests"); p.set_defaults(func=cmd_process_requests)
    p = sub.add_parser("review-prepare"); p.add_argument("--role", required=True, choices=["primary", "verifier"])
    p.add_argument("--pr", required=True, type=int); p.add_argument("--head", required=True)
    p.add_argument("--target", required=True); p.add_argument("--run-root", required=True)
    p.add_argument("--request-out", required=True); p.add_argument("--preapproval-out", required=True)
    p.set_defaults(func=cmd_review_prepare)
    p = sub.add_parser("review-start"); p.add_argument("--head", required=True); p.set_defaults(func=cmd_review_start)
    p = sub.add_parser("culprit-input"); p.add_argument("--incident", required=True); p.add_argument("--out", required=True)
    p.set_defaults(func=cmd_culprit_input)
    p = sub.add_parser("merge-gate"); p.add_argument("--pr", type=int, required=True)
    p.add_argument("--url", default="", help="workflow run URL for the statuses")
    p.set_defaults(func=cmd_merge_gate)
    p = sub.add_parser("health-check"); p.add_argument("--checks", default=",".join(HEALTH_CHECKS))
    p.add_argument("--url", default="", help="pipeline run URL for the test card")
    p.set_defaults(func=cmd_health_check)
    p = sub.add_parser("dashboard-publish", help="render live status into the Azure DevOps staging dashboard")
    p.add_argument("--dashboard-id", default=os.environ.get("STAGING_DASHBOARD_ID", ""))
    p.add_argument("--ado-url", default="", help="https://dev.azure.com/<org>/<project> (default: this pipeline's)")
    p.add_argument("--tracking-issue", default=os.environ.get("STAGING_TRACKING_ISSUE", ""))
    p.add_argument("--dashboard-team", default=os.environ.get("STAGING_DASHBOARD_TEAM", ""),
                   help="team that owns the dashboard (empty: a project dashboard)")
    p.set_defaults(func=cmd_dashboard_publish)
    p = sub.add_parser("rank-suspects"); p.add_argument("--input", required=True); p.add_argument("--out", required=True)
    p.set_defaults(func=cmd_rank_suspects)
    p = sub.add_parser("merge-queue"); p.set_defaults(func=cmd_merge_queue)
    p = sub.add_parser("bvt-admission"); p.add_argument("--stats", required=True); p.add_argument("--frozen")
    p.add_argument("--out", required=True); p.set_defaults(func=cmd_bvt_admission)
    p = sub.add_parser("bvt-quarantine"); p.add_argument("--test", action="append", default=[])
    p.add_argument("--from-admission", help="bvt-admission output; its demote list is quarantined")
    p.add_argument("--reason", default=""); p.add_argument("--release", action="store_true")
    p.set_defaults(func=cmd_bvt_quarantine)
    p = sub.add_parser("audit-export"); p.add_argument("--since", required=True); p.add_argument("--until", required=True)
    p.add_argument("--out", required=True); p.set_defaults(func=cmd_audit_export)
    p = sub.add_parser("store-copy", help="copy every state record between stores (idempotent; for migrations)")
    p.add_argument("--from", dest="source", required=True); p.add_argument("--to", required=True)
    p.add_argument("--tables", default="", help="comma-separated tables (default: every table in the source)")
    p.set_defaults(func=cmd_store_copy)
    for subparser in sub.choices.values():
        subparser.add_argument("--store", dest="store", default=argparse.SUPPRESS)
        subparser.add_argument("--repo", dest="repo", default=argparse.SUPPRESS)
        subparser.add_argument("--dry-run", dest="dry_run", action="store_true", default=argparse.SUPPRESS)
    return parser


def main(argv=None):
    args = build_parser().parse_args(argv)
    return args.func(args)
