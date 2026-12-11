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
AGENT_LABEL = "agent-authored"
FIX_LABEL = "staging-fix"
REVERT_LABEL = "revert"
BYPASS_FREEZE_LABELS = {FIX_LABEL, REVERT_LABEL}
ADMIT_LABELS = {AGENT_LABEL} | BYPASS_FREEZE_LABELS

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


def _banned_hits(text: str, banned_words):
    hits = []
    for word in banned_words or []:
        word = word.strip()
        if word and re.search(r"(?<!\w)" + re.escape(word) + r"(?!\w)", text, re.I):
            hits.append(word)
    return hits


def _human_pr_verdict(pr, policy, head) -> CheckVerdict:
    """Human PRs into staging (staging infrastructure changes) are reviewed by humans, not by the agent gates.

    They pass once enough maintainers other than the author have approved; `pr["humanApprovals"]` holds the
    logins whose latest review is APPROVED and whose association is MEMBER, OWNER or COLLABORATOR.
    """
    needed = int((policy.get("humanReview") or {}).get("minApprovals", 1))
    author = str(pr.get("author", "")).lower()
    approvers = sorted({a for a in pr.get("humanApprovals") or [] if a.lower() != author})
    if len(approvers) >= needed:
        return CheckVerdict(CHECK_NAME, "success", "Human-reviewed PR",
                            f"Not agent-authored; approved by {', '.join('@' + a for a in approvers)}.", head)
    return CheckVerdict(CHECK_NAME, "action_required", "Human PR needs maintainer approval",
                        f"PRs into staging without the '{AGENT_LABEL}' label need {needed} approval(s) from a "
                        f"maintainer other than the author ({len(approvers)} so far). Product changes by humans "
                        "should go to main.", head)


def evaluate_intake(pr: dict, policy: dict, state: PipelineState, banned_words: list) -> CheckVerdict:
    failures, actions = [], []
    labels = {label.lower() for label in pr.get("labels") or []}
    files = pr.get("files") or []
    paths = _paths(files)
    text = f"{pr.get('title') or ''}\n{pr.get('body') or ''}"
    staging = policy.get("stagingBranch") or STAGING_BRANCH

    if pr.get("baseRef") != staging:
        failures.append(f"Base branch must be {staging} (got {pr.get('baseRef')!r}).")
    elif not labels & ADMIT_LABELS:
        return _human_pr_verdict(pr, policy, pr.get("headSha", ""))
    if not labels & ADMIT_LABELS:
        failures.append(f"PR must carry the '{AGENT_LABEL}' label (or '{FIX_LABEL}'/'{REVERT_LABEL}').")
    if not pr.get("authorAllowlisted"):
        failures.append(f"Author {pr.get('author')!r} is not allowlisted for staging; send human PRs to main.")

    if state.killSwitch:
        reason = f": {state.killSwitchReason}" if state.killSwitchReason else ""
        failures.append(f"Kill switch is on{reason}. Staging intake is stopped.")
    if state.frozen and not labels & BYPASS_FREEZE_LABELS:
        failures.append(f"Staging intake is frozen; only '{FIX_LABEL}' or '{REVERT_LABEL}' PRs are accepted.")

    limits = policy.get("sizeLimits") or {}
    changed = sum(int(f.get("additions") or 0) + int(f.get("deletions") or 0) for f in files)
    if limits.get("maxChangedLines") and changed > limits["maxChangedLines"]:
        failures.append(f"Changes {changed} lines; the limit is {limits['maxChangedLines']}.")
    if limits.get("maxFiles") and len(files) > limits["maxFiles"]:
        failures.append(f"Changes {len(files)} files; the limit is {limits['maxFiles']}.")

    human = [p for p in paths if matches_any(p, policy.get("humanRequiredGlobs") or [])]
    if human:
        failures.append(
            "Human-required paths changed (" + ", ".join(human) + "). Recreate the change on a branch "
            "cut from main and open the PR against main; do not retarget this branch."
        )
    bvt_paths = [p for p in paths if matches_any(p, BVT_GLOBS)]
    disabling, bvt_props, x86 = _scan_patches(files)
    if bvt_paths or bvt_props:
        failures.append("BVT definition changed (" + ", ".join(bvt_paths + bvt_props) + "); BVT edits are human-required.")
    if disabling:
        failures.append("Test-disabling edits are not allowed: " + "; ".join(disabling) + ".")
    api = [p for p in paths if matches_any(p, PUBLIC_API_GLOBS)]
    if api:
        failures.append("Public API/IDL changed (" + ", ".join(api) + "); API changes are human-required.")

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
        actions.append("Adds x86-only code (" + ", ".join(x86) + "); staging validates x64 and arm64 only, "
                       "so this code is not tested.")

    head = pr.get("headSha", "")
    if failures:
        conclusion, title = "failure", f"Blocked: {len(failures)} intake rule(s) failed"
    elif actions:
        conclusion, title = "action_required", f"Action required: {len(actions)} item(s)"
    else:
        return CheckVerdict(CHECK_NAME, "success", "Intake policy passed", "All intake rules passed.", head)
    summary = "\n".join(f"- {reason}" for reason in failures + actions)
    return CheckVerdict(CHECK_NAME, conclusion, title, summary, head)
