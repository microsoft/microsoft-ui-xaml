"""staging-intake-policy: deterministic per-PR admission checks for staging (WI-20, WI-20b).

PR content is untrusted input; every rule here is a fixed pattern, never model judgment.
"""

import importlib.util
from pathlib import Path
import re
import sys

from . import STAGING_BRANCH
from .models import CheckVerdict, PipelineState

CHECK_NAME = "staging-intake-policy"
# Microsoft employees only: members/owners of the microsoft organization. Outside collaborators don't qualify.
TRUSTED_ASSOCIATIONS = {"MEMBER", "OWNER"}
FIX_LABEL = "staging-fix"
REVERT_LABEL = "revert"
BYPASS_FREEZE_LABELS = {FIX_LABEL, REVERT_LABEL}

BVT_GLOBS = ["test/bvt/**"]
PUBLIC_API_GLOBS = ["**/*.idl", "dxaml/xcp/dxaml/idl/**"]

_TEST_PROPERTY = r"(?:TEST_METHOD_PROPERTY|TEST_CLASS_PROPERTY|TestProperty)\s*\(\s*L?\""
TEST_DISABLING_ADDED = [
    (re.compile(r"\[\s*Ignore\b", re.I), "[Ignore] attribute"),
    (re.compile(_TEST_PROPERTY + r"Ignore\"\s*,\s*L?\"True\"", re.I), "Ignore=True test property"),
    (re.compile(r"\bAssert\.Inconclusive\b"), "Assert.Inconclusive"),
]
BVT_PROPERTY = re.compile(_TEST_PROPERTY + r"BVT\"", re.I)
TEST_METHOD_DECL = re.compile(r"^\s*TEST_METHOD\s*\(\s*(\w+)")
X86_ONLY = re.compile(r"^\s*#\s*(?:if|ifdef|ifndef|elif)\b.*\b(?:_M_IX86|_X86_)\b")


def _load_checks():
    name = "agent_staging_checks"
    if name in sys.modules:
        return sys.modules[name]
    path = Path(__file__).resolve().parents[1] / "scripts" / "agent_staging_checks.py"
    spec = importlib.util.spec_from_file_location(name, path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    sys.modules[name] = module
    return module


matches_any = _load_checks().matches_any


def _norm(path: str) -> str:
    path = (path or "").replace("\\", "/")
    while path.startswith("./") or path.startswith("/"):
        path = path[2:] if path.startswith("./") else path[1:]
    return path


def _paths(files):
    out = []
    for f in files:
        for key in ("path", "previousPath", "previous_filename"):
            if f.get(key):
                out.append(_norm(f[key]))
    return list(dict.fromkeys(out))


def _diff_lines(patch: str):
    """Yield ('+'|'-', text) for added and removed lines, skipping file headers."""
    for line in (patch or "").splitlines():
        if line.startswith("+++") or line.startswith("---"):
            continue
        if line[:1] in ("+", "-"):
            yield line[0], line[1:]


def _scan_patches(files):
    disabling, bvt, x86 = [], [], []
    removed_tests, added_tests = {}, set()
    for f in files:
        path = _norm(f.get("path", ""))
        for sign, text in _diff_lines(f.get("patch", "")):
            if BVT_PROPERTY.search(text):
                bvt.append(f"{path}: {'adds' if sign == '+' else 'removes'} a BVT test property")
            match = TEST_METHOD_DECL.match(text)
            if sign == "-":
                if match:
                    removed_tests.setdefault(match.group(1), path)
                continue
            if match:
                added_tests.add(match.group(1))
            for pattern, label in TEST_DISABLING_ADDED:
                if pattern.search(text):
                    disabling.append(f"{path}: adds {label}")
            if X86_ONLY.search(text):
                x86.append(path)
    for name, path in removed_tests.items():
        if name not in added_tests:
            disabling.append(f"{path}: removes TEST_METHOD({name})")
    return disabling, bvt, sorted(set(x86))


def _file_list_failure(pr: dict, files):
    """Fail closed unless the changed-file list was read completely: every path-based rule depends on it."""
    if pr.get("filesError"):
        return f"Could not read the PR's changed files ({pr['filesError']}); the intake check fails closed."
    expected = pr.get("changedFiles")
    if not isinstance(expected, int) or isinstance(expected, bool) or expected != len(files):
        return (f"The PR's changed-file list is incomplete (read {len(files)} of {expected!r} files, for example "
                "because the API truncates large PRs); the intake check fails closed. Split the PR.")
    return ""


def _infrastructure_only_failure(paths, policy: dict):
    """A PR that touches any infrastructure path may contain only approved infrastructure files."""
    rule = policy.get("infrastructureOnly") or {}
    infra_globs, approved_globs = rule.get("infraGlobs"), rule.get("approvedGlobs")
    if not infra_globs or not approved_globs:
        return "Policy has no infrastructureOnly.infraGlobs/approvedGlobs; the intake check fails closed."
    infra = [p for p in paths if matches_any(p, infra_globs)]
    if not infra:
        return ""
    other = [p for p in paths if not matches_any(p, approved_globs)]
    if not other:
        return ""
    return ("Infrastructure PRs may contain only approved infrastructure files (" + ", ".join(approved_globs)
            + "). This PR touches infrastructure (" + ", ".join(infra) + ") and also non-approved files ("
            + ", ".join(other) + "); split product and infrastructure changes, and do not change existing "
            "pipelines.")


def _banned_hits(text: str, banned_words):
    hits = []
    for word in banned_words or []:
        word = word.strip()
        if word and re.search(r"(?<!\w)" + re.escape(word) + r"(?!\w)", text, re.I):
            hits.append(word)
    return hits


def evaluate_intake(pr: dict, policy: dict, state: PipelineState, banned_words: list) -> CheckVerdict:
    failures, actions = [], []
    labels = {label.lower() for label in pr.get("labels") or []}
    files = pr.get("files") or []
    paths = _paths(files)
    text = f"{pr.get('title') or ''}\n{pr.get('body') or ''}"
    staging = policy.get("stagingBranch") or STAGING_BRANCH

    notes = []
    # Every PR into staging, agent- or human-authored, is gated by these rules and the two agent reviewers
    # (winui-agent-review/primary and /verifier); humans review at promotion to main.
    if pr.get("baseRef") != staging:
        failures.append(f"Base branch must be {staging} (got {pr.get('baseRef')!r}).")
    repo = pr.get("repo") or ""
    # A deleted fork reports no head repository; treat anything that isn't this repo as a fork.
    if repo and (pr.get("headRepo") or "").lower() != repo.lower():
        failures.append("PRs into staging must come from a branch in this repository, not a fork.")
    if not (pr.get("authorAllowlisted") or str(pr.get("authorAssociation", "")).upper() in TRUSTED_ASSOCIATIONS):
        failures.append(f"Author {pr.get('author')!r} is not a member of the microsoft organization (Microsoft "
                        "employees only) or an allowlisted Microsoft automation account; outside contributions go "
                        "to main.")

    if state.killSwitch:
        reason = f": {state.killSwitchReason}" if state.killSwitchReason else ""
        failures.append(f"Kill switch is on{reason}. Staging intake is stopped.")
    if state.frozen and not labels & BYPASS_FREEZE_LABELS:
        failures.append(f"Staging intake is frozen; only '{FIX_LABEL}' or '{REVERT_LABEL}' PRs are accepted.")

    file_list = _file_list_failure(pr, files)
    if file_list:
        failures.append(file_list)
    infra_only = _infrastructure_only_failure(paths, policy)
    if infra_only:
        failures.append(infra_only)

    limits = policy.get("sizeLimits") or {}
    changed = sum(int(f.get("additions") or 0) + int(f.get("deletions") or 0) for f in files)
    if limits.get("maxChangedLines") and changed > limits["maxChangedLines"]:
        failures.append(f"Changes {changed} lines; the limit is {limits['maxChangedLines']}.")
    if limits.get("maxFiles") and len(files) > limits["maxFiles"]:
        failures.append(f"Changes {len(files)} files; the limit is {limits['maxFiles']}.")

    bvt_paths = [p for p in paths if matches_any(p, BVT_GLOBS)]
    disabling, bvt_props, x86 = _scan_patches(files)
    if bvt_paths or bvt_props:
        notes.append("BVT definition changed (" + ", ".join(bvt_paths + bvt_props) + "); the agent reviewers check it.")
    if disabling:
        failures.append("Test-disabling edits are not allowed: " + "; ".join(disabling) + ".")
    api = [p for p in paths if matches_any(p, PUBLIC_API_GLOBS)]
    if api:
        notes.append("Public API/IDL changed (" + ", ".join(api) + "); API review happens at promotion to main.")

    banned = _banned_hits(text, banned_words)
    if banned:
        failures.append("Banned words in title or body: " + ", ".join(banned) + ".")

    security = policy.get("securitySensitive") or {}
    flags = []
    if security.get("label") and security["label"].lower() in labels:
        flags.append(f"label '{security['label']}'")
    sensitive_paths = [p for p in paths if matches_any(p, security.get("globs") or [])]
    if sensitive_paths:
        flags.append("paths " + ", ".join(sensitive_paths))
    for pattern in security.get("textPatterns") or []:
        if re.search(pattern, text, re.I):
            flags.append(f"text matches /{pattern}/")
    signoff = (security.get("signoffLabel") or "security-signoff").lower()
    if flags and signoff not in labels:
        actions.append(f"Security-sensitive ({'; '.join(flags)}): requires the '{signoff}' label.")
    if x86:
        notes.append("Adds x86-only code (" + ", ".join(x86) + "); staging validates x64 and arm64 only, so it is "
                     "first tested by the full pipeline at promotion.")

    head = pr.get("headSha", "")
    if failures:
        conclusion, title = "failure", f"Blocked: {len(failures)} intake rule(s) failed"
    elif actions:
        conclusion, title = "action_required", f"Action required: {len(actions)} item(s)"
    else:
        summary = "All intake rules passed." + "".join(f"\n- Note: {n}" for n in notes)
        return CheckVerdict(CHECK_NAME, "success", "Intake policy passed", summary, head)
    summary = "\n".join(f"- {reason}" for reason in failures + actions + [f"Note: {n}" for n in notes])
    return CheckVerdict(CHECK_NAME, conclusion, title, summary, head)
